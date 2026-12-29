#pragma once
// Native landscape controls screen. Rectangles are logical landscape pixels
// shared by hit testing and rendering (bottom LCD 320x240). Text writes only
// its offscreen RGB565 buffers; App::PresentIfDirty owns BGR8 conversion/swap.
#include "visual/nocturne_legacy_ui.h"
#include "reader/reader_custom_bindings.h"
#include "shared/controls_menu_layout.h"
#include "shared/orientation_utils.h"
#include "manga_translations.h"
#include <algorithm>
#include <string>

namespace nocturne_controls {
using reader_custom_bindings::CustomReaderAction;
using reader_custom_bindings::PhysKey;
using reader_custom_bindings::CustomBindings;
static constexpr int Count=(int)CustomReaderAction::COUNT;
static constexpr int Rows=8;
struct Rect {int x,y,w,h; bool hit(int px,int py)const{return px>=x&&px<x+w&&py>=y&&py<y+h;}};
static constexpr Rect Previous{244,4,32,24}, Next{280,4,32,24};
static constexpr Rect Assign{8,208,96,28}, Reset{112,208,96,28}, Back{216,208,96,28};
static constexpr Rect Swap{8,208,148,28}, Cancel{164,208,148,28};
static constexpr Rect CancelCapture{216,208,96,28};
inline constexpr Rect Row(int row){return {8,34+21*row,304,19};}
enum class Phase{Normal,Rebind,Conflict};
enum class TouchAction{None,Row,Previous,Next,Assign,Reset,Back,Swap,Cancel};
struct TouchHit{TouchAction action;int index;TouchHit(TouchAction a=TouchAction::None,int i=-1):action(a),index(i){}};
inline int ScrollFor(int selected,int first){
 selected=std::max(0,std::min(Count-1,selected));
 first=std::max(0,std::min(Count-Rows,first));
 if(selected<first)return selected;
 if(selected>=first+Rows)return selected-Rows+1;
 return first;
}
inline TouchHit Hit(Phase phase,int first,int x,int y){
 if(x<0||x>=320||y<0||y>=240)return {};
 if(phase==Phase::Conflict){if(Swap.hit(x,y))return {TouchAction::Swap,-1};if(Cancel.hit(x,y))return {TouchAction::Cancel,-1};return {};}
 if(phase==Phase::Rebind){return CancelCapture.hit(x,y)?TouchHit{TouchAction::Cancel,-1}:TouchHit{};}
 if(Previous.hit(x,y))return {TouchAction::Previous,-1};
 if(Next.hit(x,y))return {TouchAction::Next,-1};
 if(Assign.hit(x,y))return {TouchAction::Assign,-1};
 if(Reset.hit(x,y))return {TouchAction::Reset,-1};
 if(Back.hit(x,y))return {TouchAction::Back,-1};
 first=std::max(0,std::min(Count-Rows,first));
 for(int i=0;i<Rows&&first+i<Count;++i)if(Row(i).hit(x,y))return {TouchAction::Row,first+i};
 return {};
}
// Render orientation must not become the persisted reader orientation/key map.
// The physical reader scheme still swaps shoulder keys for right-handed book
// mode exactly as App::ApplyRenderOrientation does in the actual reader.
template<class KeyMapT>
inline KeyMapT ReaderKeys(KeyMapT key,unsigned char reader_orientation,
                          uint32_t l,uint32_t r,uint32_t zl,uint32_t zr){
 bool right=orientation_utils::IsTurnedRight(reader_orientation);
 key.l=right?r:l;key.r=right?l:r;key.zl=right?zr:zl;key.zr=right?zl:zr;
 return key;
}
inline int PageStep(int selected,bool next){return std::max(0,std::min(Count-1,selected+(next?Rows:-Rows)));}
inline const char* Local(int lang,const char* es,const char* en,const char* ru,const char* it){return lang==5?it:lang==2?ru:lang==1?en:es;}
inline const char* T(int lang,const char* es){return m3::locale::TranslateCStr(static_cast<m3::locale::Lang>(lang),es);}
inline PhysKey DisplayedPhysicalKey(PhysKey key,unsigned char reader_orientation){
 if(!orientation_utils::IsTurnedRight(reader_orientation))return key;
 switch(key){case PhysKey::KEY_L:return PhysKey::KEY_R;case PhysKey::KEY_R:return PhysKey::KEY_L;case PhysKey::KEY_ZL:return PhysKey::KEY_ZR;case PhysKey::KEY_ZR:return PhysKey::KEY_ZL;default:return key;}
}
inline const char* Value(PhysKey key,int lang,unsigned char reader_orientation){return key==PhysKey::KEY_NONE?T(lang,"(predeterminado)"):reader_custom_bindings::PhysKeyName(DisplayedPhysicalKey(key,reader_orientation),lang);}
inline int PrefixMeasure(const char *text,size_t bytes,void *context){return static_cast<Text *>(context)->GetStringAdvance(std::string(text,bytes).c_str());}
inline std::string Fit(Text*t,const char *s,int width){
 if(!s||width<=0)return {};
 if(t->GetStringAdvance(s)<=width)return s;
 const int dots=t->GetStringAdvance("...");if(dots>=width)return {};
 return std::string(s,controls_menu_layout::FitPrefixBytes(s,width-dots,PrefixMeasure,t))+"...";
}
inline void Label(Text*t,int x,int baseline,int width,const char*s,int color=nocturne_legacy::Ivory){
 t->SetTextColorOverride(nocturne_legacy::rgb(color));t->SetPen((u16)x,(u16)baseline);t->PrintString(Fit(t,s,width).c_str());
}
inline void Right(Text*t,int right,int baseline,int width,const char*s,int color=nocturne_legacy::Ivory){
 auto text=Fit(t,s,width);Label(t,right-t->GetStringAdvance(text.c_str()),baseline,width,text.c_str(),color);
}
inline void Center(Text*t,Rect box,const char*s,int color){
 auto text=Fit(t,s,box.w-8);const int baseline=box.y+(box.h+t->GetAscent()-t->GetDescent())/2;
 Label(t,box.x+(box.w-t->GetStringAdvance(text.c_str()))/2,baseline,box.w-8,text.c_str(),color);
}
inline void Button(Text*t,Rect r,const char*s,bool active=false){
 using namespace nocturne_legacy;slant(t,r.x,r.y,r.w,r.h,4,active?Ivory:Panel);
 span(t,r.x+6,r.y+r.h-2,r.w-12,1,active?Carmine:Crimson);
 Center(t,r,s,active?Ink:Ivory);
}
inline void Arrow(Text*t,Rect r,bool next,bool active){
 using namespace nocturne_legacy;slant(t,r.x,r.y,r.w,r.h,3,Ink);
 const int color=active?Ivory:Muted,cx=r.x+r.w/2,cy=r.y+r.h/2;
 for(int i=0;i<5;++i){int y=cy+(next?2-i:i-2);span(t,cx-i,y,2*i+1,1,color);}
}
struct Model {
 CustomBindings bindings=reader_custom_bindings::DefaultBindings();
 int lang=0,selected=0,first=0,rebind_action=-1,conflict_with=-1;
 unsigned char reader_orientation=orientation_utils::ORIENT_TURNED_LEFT;
 PhysKey conflict_key=PhysKey::KEY_NONE;
 Phase phase=Phase::Normal;
};
// Same function compiled in native controls and the canary/render fixture.
inline void Render(Text*t,const Model&model){
 using namespace nocturne_legacy;
 using reader_custom_bindings::ActionLabel;
 const int lang=model.lang,selected=std::max(0,std::min(Count-1,model.selected));
 const int first=ScrollFor(selected,model.first);
 const auto action=static_cast<CustomReaderAction>(selected);
 const char *selectedName=ActionLabel(action,lang);
 const PhysKey binding=model.bindings.keys[selected];
 const char *phaseName=model.phase==Phase::Conflict?Local(lang,"CONFLICTO","CONFLICT","КОНФЛИКТ","CONFLITTO"):
     model.phase==Phase::Rebind?Local(lang,"ASIGNACIÓN","ASSIGNMENT","НАЗНАЧЕНИЕ","ASSEGNAZIONE"):
     Local(lang,"ACCIÓN ACTIVA","ACTIVE ACTION","АКТИВНОЕ ДЕЙСТВИЕ","AZIONE ATTIVA");
 const int style=t->GetStyle(),size=t->GetPixelSize(),margin=t->margin.bottom;
 const bool wrap=t->IsAutoWrapEnabled();auto *previous=t->GetScreen();
 t->margin.bottom=0;t->SetAutoWrapEnabled(false);t->SetStyle(TEXT_STYLE_BROWSER);t->SetPixelSize(12);
 // Top: active action, previous key, exact pending/conflicting owner and guidance.
 t->SetScreen(t->screenleft);field(t,false);
 slant(t,0,0,400,34,10,Carmine);span(t,0,34,400,2,Crimson);
 Label(t,16,23,285,T(lang,"Controles personalizados"));
 const std::string counter=std::to_string(selected+1)+" / "+std::to_string(Count);
 Right(t,384,23,70,counter.c_str());
 slant(t,14,48,372,87,9,Panel);span(t,28,53,55,2,Crimson);
 Label(t,28,69,340,phaseName,Muted);
 t->SetPixelSize(18);Label(t,28,94,340,selectedName);t->SetPixelSize(12);
 const std::string actual=std::string(Local(lang,"Actual: ","Current: ","Сейчас: ","Attuale: "))+Value(binding,lang,model.reader_orientation);
 Label(t,28,116,340,actual.c_str());
 slant(t,14,144,372,64,7,Ink);
 if(model.phase==Phase::Conflict&&model.conflict_with>=0&&model.conflict_with<Count){
  std::string used=std::string(Local(lang,"Tecla: ","Key: ","Клавиша: ","Tasto: "))+Value(model.conflict_key,lang,model.reader_orientation);
  Label(t,28,160,340,used.c_str(),Ivory);
  std::string other=std::string(Local(lang,"Usada por: ","Used by: ","Занято: ","Usato da: "))+ActionLabel(static_cast<CustomReaderAction>(model.conflict_with),lang);
  Label(t,28,178,340,other.c_str(),Muted);
  Label(t,28,196,340,Local(lang,"A: intercambiar   B/SELECT/START: cancelar","A: swap   B/SELECT/START: cancel","A: обменять   B/SELECT/START: отмена","A: scambia   B/SELECT/START: annulla"));
 }else if(model.phase==Phase::Rebind){
  Label(t,28,164,340,T(lang,"Pulsa una tecla para la acción"));
  Label(t,28,185,340,Local(lang,"Toca Cancelar para salir de captura","Tap Cancel to leave key capture","Нажмите Отмена для выхода","Tocca Annulla per uscire"),Muted);
 }else{
  Label(t,28,164,340,Local(lang,"Cruceta o pantalla táctil: seleccionar","D-pad or touch: select","Крестовина или экран: выбрать","Croce o touch: seleziona"));
  Label(t,28,183,340,T(lang,"A: asignar   X: predeterminado"));
  Label(t,28,201,340,T(lang,"START: volver"),Muted);
 }
 span(t,0,217,400,23,Ink);span(t,0,217,400,1,Crimson);
 Label(t,14,232,372,Local(lang,"Manga3DS / Configuración del lector","Manga3DS / Reader settings","Manga3DS / Настройки чтения","Manga3DS / Impostazioni lettore"),Muted);
 // Bottom: list of real actions and current assignments. Header arrows and
 // footer buttons are the same rectangles consumed by Hit; spaces are inert.
 t->SetScreen(t->screenright);field(t,false);slant(t,0,0,320,31,9,Carmine);
 t->SetPixelSize(14);Label(t,12,22,208,T(lang,"Controles"));t->SetPixelSize(12);
 Arrow(t,Previous,false,model.phase==Phase::Normal&&selected>0);
 Arrow(t,Next,true,model.phase==Phase::Normal&&selected<Count-1);
 for(int i=0;i<Rows&&first+i<Count;++i){
  const int n=first+i;const Rect r=Row(i);const bool picked=n==selected;
  slant(t,r.x,r.y,r.w,r.h,4,picked?Ivory:Panel);
  if(picked)span(t,r.x+6,r.y+4,3,r.h-8,Carmine);
  const int textcolor=picked?Ink:Ivory,base=r.y+(r.h+t->GetAscent()-t->GetDescent())/2;
  const char *value=(model.phase==Phase::Rebind&&n==model.rebind_action)?T(lang,"Pulsa tecla..."):Value(model.bindings.keys[n],lang,model.reader_orientation);
  Label(t,20,base,161,ActionLabel(static_cast<CustomReaderAction>(n),lang),textcolor);
  Right(t,302,base,112,value,picked?Ink:Muted);
 }
 if(model.phase==Phase::Normal){
  Button(t,Assign,Local(lang,"A Asignar","A Assign","A Назначить","A Assegna"),true);
  Button(t,Reset,Local(lang,"X Restaurar","X Defaults","X Сброс","X Ripristina"));
  Button(t,Back,Local(lang,"START Volver","START Back","START Назад","START Indietro"));
 }else if(model.phase==Phase::Conflict){
  Button(t,Swap,Local(lang,"A Intercambiar","A Swap","A Обменять","A Scambia"),true);
  Button(t,Cancel,Local(lang,"Cancelar","Cancel","Отмена","Annulla"));
 }else{
  Label(t,13,225,194,T(lang,"Pulsa tecla..."),Muted);
  Button(t,CancelCapture,Local(lang,"Cancelar","Cancel","Отмена","Annulla"));
 }
 end(t);t->SetPixelSize(size);t->SetStyle(style);t->margin.bottom=margin;t->SetAutoWrapEnabled(wrap);t->SetScreen(previous);
 t->MarkAllScreensDirty();
}
} // namespace nocturne_controls
