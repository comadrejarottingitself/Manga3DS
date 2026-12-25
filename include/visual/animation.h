// R12-PREPARATION: light sprite animation state machine for the mascot.
// Features: configurable per-frame duration, loop/once clips, validated
// transitions, short cross-fade between states, transparency, integer
// pixel-perfect scaling, no allocations per frame, non-blocking (Update and
// Draw are pure time-driven functions), controlled atlas lifetime and an
// on/off switch.
// Pure header: no 3DS dependencies, C++11 compatible.
#pragma once

#include <stdint.h>
#include "sprite_atlas.h"

namespace m3 {
namespace visual {

struct AnimatorConfig {
  int scale;             // 1..3, pixel-perfect nearest neighbour
  bool enabled;          // false = Draw() is a no-op
  bool reducedMotion;    // true = cross-fade disabled, blink/sleep usable
  uint16_t crossfadeMs;  // 0..500, duration of state cross-fade

  AnimatorConfig()
      : scale(2), enabled(false), reducedMotion(false), crossfadeMs(120) {}
  void Clamp() {
    if (scale < 1) scale = 1;
    if (scale > 3) scale = 3;
    if (crossfadeMs > 500) crossfadeMs = 500;
  }
};

class MascotAnimator {
 public:
  MascotAnimator() : set_(0), cfg_(), state_(MascotState::Breathe),
                     clip_(0), frameIndex_(0), frameElapsedMs_(0),
                     lastNowMs_(0), finished_(false), started_(false),
                     prevState_(MascotState::Count), prevClip_(0),
                     prevFrameIndex_(0), transitionElapsedMs_(0),
                     transitionActive_(false), transitionMs_(0) {}

  void Init(const ClipSet *set, const AnimatorConfig &cfg, uint32_t nowMs) {
    set_ = set;
    cfg_ = cfg;
    cfg_.Clamp();
    state_ = MascotState::Breathe;
    clip_ = set_ ? FindClip(*set_, state_) : 0;
    if (!clip_ && set_ && set_->clipCount > 0) clip_ = &set_->clips[0];
    frameIndex_ = 0;
    frameElapsedMs_ = 0;
    lastNowMs_ = nowMs;
    finished_ = false;
    started_ = false;
    prevState_ = MascotState::Count;
    prevClip_ = 0;
    prevFrameIndex_ = 0;
    transitionActive_ = false;
    transitionElapsedMs_ = 0;
    transitionMs_ = 0;
    if (cfg_.enabled && clip_) started_ = true;
  }

  // Enables/disables without freeing the clip tables. When disabled the
  // animator freezes at the current frame and Draw() draws nothing.
  void SetEnabled(bool on, uint32_t nowMs) {
    if (cfg_.enabled == on) return;
    cfg_.enabled = on;
    lastNowMs_ = nowMs;
    if (on && set_ && !clip_) {
      clip_ = FindClip(*set_, state_);
      if (!clip_ && set_->clipCount > 0) clip_ = &set_->clips[0];
    }
    if (on) started_ = true;
  }
  bool Enabled() const { return cfg_.enabled; }
  void SetScale(int scale) {
    cfg_.scale = scale;
    cfg_.Clamp();
  }
  int Scale() const { return cfg_.scale; }
  void SetReducedMotion(bool on) { cfg_.reducedMotion = on; }
  void SetCrossfadeMs(uint16_t ms) {
    cfg_.crossfadeMs = ms;
    cfg_.Clamp();
  }
  const AnimatorConfig &Config() const { return cfg_; }

  MascotState State() const { return state_; }
  MascotState PreviousState() const { return prevState_; }
  bool InTransition() const { return transitionActive_; }
  bool Finished() const { return finished_; }
  uint8_t FrameInClip() const { return frameIndex_; }
  uint16_t SpriteIndex() const {
    if (!clip_ || !set_ || frameIndex_ >= clip_->frameCount) return 0;
    const uint8_t fi = (uint8_t)(clip_->firstFrame + frameIndex_);
    if (fi >= set_->frameCount) return 0;
    return set_->frames[fi].sprite;
  }
  uint16_t CurrentFrameDurationMs() const {
    if (!clip_ || !set_ || frameIndex_ >= clip_->frameCount) return 0;
    return set_->frames[clip_->firstFrame + frameIndex_].durationMs;
  }
  uint16_t CurrentFrameElapsedMs() const { return frameElapsedMs_; }
  uint16_t CurrentFrameRemainingMs() const {
    const uint16_t d = CurrentFrameDurationMs();
    return d > frameElapsedMs_ ? (uint16_t)(d - frameElapsedMs_) : 0;
  }
  MascotState SuggestedNext() const {
    return clip_ ? clip_->fallback : MascotState::Count;
  }

  // Transition rule: from the current clip, 'to' is allowed if the clip's
  // allowedNextMask contains it, or if it equals the clip's fallback.
  bool CanPlay(MascotState to) const {
    if (!set_) return false;
    if (!FindClip(*set_, to)) return false;
    if (!clip_) return true;
    if (to == state_) return true;
    if (clip_->allowedNextMask & StateBit(to)) return true;
    if (clip_->fallback != MascotState::Count && to == clip_->fallback)
      return true;
    return false;
  }

  // Starts a clip. force=true bypasses the transition rules (used for the
  // tutorial and the settings preview). Returns false if the state has no
  // clip or the transition is not allowed.
  bool Play(MascotState to, uint32_t nowMs, bool force = false) {
    if (!set_) return false;
    const AnimationClip *next = FindClip(*set_, to);
    if (!next) return false;
    if (!force && !CanPlay(to)) return false;
    if (to == state_ && !finished_) {
      // Restart the same clip only on explicit force.
      if (!force) return true;
    }
    // Snapshot current sprite for the cross-fade (no allocation).
    if (clip_ && cfg_.crossfadeMs > 0 && !cfg_.reducedMotion && started_ &&
        to != state_) {
      prevClip_ = clip_;
      prevFrameIndex_ = frameIndex_;
      prevState_ = state_;
      transitionActive_ = true;
      transitionElapsedMs_ = 0;
      transitionMs_ = cfg_.crossfadeMs;
    } else {
      transitionActive_ = false;
      prevClip_ = 0;
      prevState_ = MascotState::Count;
    }
    state_ = to;
    clip_ = next;
    frameIndex_ = 0;
    frameElapsedMs_ = 0;
    lastNowMs_ = nowMs;
    finished_ = false;
    started_ = true;
    return true;
  }

  // Advances time. Pure integer math, no allocation, does not block.
  // Handles large deltas by skipping whole frames.
  void Update(uint32_t nowMs) {
    if (!clip_ || !set_ || !cfg_.enabled) {
      lastNowMs_ = nowMs;
      return;
    }
    uint32_t delta = nowMs >= lastNowMs_ ? nowMs - lastNowMs_ : 0;
    lastNowMs_ = nowMs;
    if (transitionActive_) {
      transitionElapsedMs_ += delta;
      if (transitionElapsedMs_ >= transitionMs_) {
        transitionActive_ = false;
        prevClip_ = 0;
        prevState_ = MascotState::Count;
      }
    }
    if (!started_) started_ = true;
    if (finished_) return;
    frameElapsedMs_ += delta;
    // Guard: cap iterations to avoid a huge loop after a long pause.
    int guard = 0;
    while (clip_ && frameIndex_ < clip_->frameCount && guard++ < 64) {
      const uint16_t d = set_->frames[clip_->firstFrame + frameIndex_].durationMs;
      if (frameElapsedMs_ < d) break;
      frameElapsedMs_ -= d;
      if (frameIndex_ + 1 < clip_->frameCount) {
        ++frameIndex_;
      } else {
        if (clip_->mode == PlayMode::Loop) {
          frameIndex_ = 0;
        } else {
          // Hold the last frame; keep elapsed within the last frame.
          frameElapsedMs_ = d;
          finished_ = true;
          break;
        }
      }
    }
    if (!clip_) finished_ = true;
  }

  // Draws the current sprite with integer pixel-perfect scaling. Alpha is
  // per-pixel from RGBA4444 (0 = transparent). During a cross-fade the old
  // frame is drawn first and the new one fades in. No allocation.
  template <typename Sink>
  void Draw(Sink &sink, const AtlasTexture &atlas, int x, int y) const {
    if (!cfg_.enabled || !set_ || !clip_ || !atlas.valid) return;
    if (transitionActive_ && prevClip_ && prevFrameIndex_ < prevClip_->frameCount) {
      DrawOne(sink, atlas, prevClip_, prevFrameIndex_, x, y, 255);
      const int t = transitionMs_ > 0
                        ? (transitionElapsedMs_ * 255) / transitionMs_
                        : 255;
      DrawOne(sink, atlas, clip_, frameIndex_, x, y, t > 255 ? 255 : t);
    } else {
      DrawOne(sink, atlas, clip_, frameIndex_, x, y, 255);
    }
  }

  // Draws a specific state clip at a fixed local frame (used by the
  // tutorial static pose / settings preview). Returns false if missing.
  template <typename Sink>
  bool DrawPose(Sink &sink, const AtlasTexture &atlas, MascotState state,
                int x, int y, uint8_t frame = 0) const {
    if (!cfg_.enabled || !set_) return false;
    const AnimationClip *c = FindClip(*set_, state);
    if (!c || !atlas.valid) return false;
    if (frame >= c->frameCount) frame = 0;
    DrawOne(sink, atlas, c, frame, x, y, 255);
    return true;
  }

 private:
  template <typename Sink>
  void DrawOne(Sink &sink, const AtlasTexture &atlas,
               const AnimationClip *clip, uint8_t frameIdx, int x, int y,
               int globalAlpha) const {
    if (!clip || !set_ || frameIdx >= clip->frameCount) return;
    const ClipFrame &cf = set_->frames[clip->firstFrame + frameIdx];
    if (cf.sprite >= set_->spriteCount) return;
    const SpriteRect &sr = set_->sprites[cf.sprite];
    const uint8_t *pixels = atlas.PixelData();
    if (!pixels) return;
    const int scale = cfg_.scale < 1 ? 1 : (cfg_.scale > 3 ? 3 : cfg_.scale);
    const int ox = x + cf.dx * scale;
    const int oy = y + cf.dy * scale;
    for (int j = 0; j < (int)sr.h; ++j) {
      const int ay = oy + j * scale;
      if (ay + scale <= 0 || ay >= sink.Height()) continue;
      for (int i = 0; i < (int)sr.w; ++i) {
        const int ax = ox + i * scale;
        if (ax + scale <= 0 || ax >= sink.Width()) continue;
        const size_t idx =
            ((size_t)(sr.y + j) * (size_t)atlas.width + (size_t)(sr.x + i)) * 2u;
        int r, g, b, a;
        UnpackRgba4444(ReadU16Le(pixels + idx), r, g, b, a);
        if (a == 0) continue;
        int alpha = (a * globalAlpha) / 255;
        if (alpha <= 0) continue;
        const Color color = Rgb(r, g, b);
        for (int sy = 0; sy < scale; ++sy) {
          for (int sx = 0; sx < scale; ++sx) {
            const int px = ax + sx;
            const int py = ay + sy;
            if (px < 0 || py < 0 || px >= sink.Width() || py >= sink.Height())
              continue;
            if (alpha >= 255) {
              sink.Pixel(px, py, color);
            } else {
              sink.BlendPixel(px, py, color, alpha);
            }
          }
        }
      }
    }
  }

  const ClipSet *set_;
  AnimatorConfig cfg_;
  MascotState state_;
  const AnimationClip *clip_;
  uint8_t frameIndex_;
  uint32_t frameElapsedMs_;
  uint32_t lastNowMs_;
  bool finished_;
  bool started_;
  MascotState prevState_;
  const AnimationClip *prevClip_;
  uint8_t prevFrameIndex_;
  uint32_t transitionElapsedMs_;
  bool transitionActive_;
  uint16_t transitionMs_;
};

// Helper used in tests / tools: returns the frame table pointer for a clip.
inline const ClipFrame *ClipFrameAt(const ClipSet &set,
                                    const AnimationClip &clip, uint8_t index) {
  if (index >= clip.frameCount) return 0;
  return &set.frames[clip.firstFrame + index];
}

} // namespace visual
} // namespace m3
