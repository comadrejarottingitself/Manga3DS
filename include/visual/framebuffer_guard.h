#pragma once

#include <cstddef>
#include <cstdint>

namespace nocturne_fb {

// A borrowed, current-frame view. A 3DS physical framebuffer is rotated:
// API width=240 (column stride), height=320/400 (logical display width).
// Never retain this view across swaps, format changes, wide mode, GPU or
// console takeover. Only the main rendering thread may construct/use it.
// This helper intentionally refuses all but standard, exact BGR8 geometry;
// it does not switch formats, resize buffers, or seize the console/reader.
class View {
public:
    enum { Rows = 240, BytesPerPixel = 3 };
    struct Bounds {
        int x0, y0, x1, y1;
        bool empty() const { return x0 >= x1 || y0 >= y1; }
    };

    View() : data_(nullptr), columns_(0) {}

    static View Acquire(std::uint8_t *data, bool bgr8, int physicalWidth,
                        int physicalHeight, int logicalWidth, bool wide = false) {
        if (!data || !bgr8 || wide || physicalWidth != Rows ||
            (logicalWidth != 320 && logicalWidth != 400) ||
            physicalHeight != logicalWidth)
            return View();
        View v;
        v.data_ = data;
        v.columns_ = logicalWidth;
        return v;
    }

    bool ready() const { return data_ != nullptr; }
    int width() const { return columns_; }

    // Logical (x,y) to 3-byte BGR pixel. Vertical adjacent pixels in memory
    // go towards smaller logical y; x goes to the next physical column.
    std::uint8_t *pixel(int x, int y) const { return column(x,y,1); }

    // Validated contiguous run of N pixels starting at (x,y), then y-1,...
    // y-(count-1). Returning null means a caller must not perform a raw write.
    std::uint8_t *column(int x, int y, int count) const {
        if (!ready() || x < 0 || x >= columns_ || y < 0 || y >= Rows ||
            count <= 0 || count > y + 1)
            return nullptr;
        const std::size_t offset = BytesPerPixel *
            (static_cast<std::size_t>(x) * Rows + (Rows - 1 - y));
        return data_ + offset;
    }

    // Clip potentially negative/extreme rectangles without signed overflow.
    Bounds clip(int x, int y, int width, int height) const {
        if (!ready() || width <= 0 || height <= 0)
            return Bounds{0,0,0,0};
        const std::int64_t x1 = std::int64_t(x) + width;
        const std::int64_t y1 = std::int64_t(y) + height;
        return Bounds{clamp(x,columns_),clamp(y,Rows),clamp(x1,columns_),clamp(y1,Rows)};
    }

private:
    std::uint8_t *data_;
    int columns_;
    static int clamp(std::int64_t value,int upper) {
        return value <= 0 ? 0 : value >= upper ? upper : static_cast<int>(value);
    }
};

} // namespace nocturne_fb
