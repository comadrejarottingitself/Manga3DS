#pragma once

namespace manga_settings_menu {
// This state affects navigation only. No preference or storage key is changed.
enum class Page { Root, Reading, Interface, Content, System };
enum class Setting { ReadingGroup, InterfaceGroup, ContentGroup, SystemGroup,
 Rotation, Direction, Immersive, Controls, Quality, Sharp, Engine, Motion, Theme, Model, Provider,
 ContentLanguage, Language, Diagnostics, SessionReport, Logs, Tutorial, Licenses, Update, Exit };
inline Page GroupOf(Setting action){
 switch(action){
 case Setting::Rotation:case Setting::Direction:case Setting::Immersive:case Setting::Controls:case Setting::Quality:case Setting::Sharp:case Setting::Engine:return Page::Reading;
 case Setting::Motion:case Setting::Theme:case Setting::Language:return Page::Interface;
 case Setting::Provider:case Setting::ContentLanguage:case Setting::Diagnostics:return Page::Content;
 case Setting::Model:case Setting::SessionReport:case Setting::Logs:case Setting::Tutorial:case Setting::Licenses:case Setting::Update:return Page::System;
 default:return Page::Root;
 }
}
inline Page Target(Setting action){
 switch(action){
 case Setting::ReadingGroup:return Page::Reading;
 case Setting::InterfaceGroup:return Page::Interface;
 case Setting::ContentGroup:return Page::Content;
 case Setting::SystemGroup:return Page::System;
 default:return Page::Root;
 }
}
inline const char* Label(Page page){
 switch(page){
 case Page::Reading:return "Lectura";
 case Page::Interface:return "Interfaz";
 case Page::Content:return "Contenido";
 case Page::System:return "Sistema";
 default:return "Ajustes";
 }
}
// Shared touch geometry for the visibly labelled Back button in the header.
constexpr int BackX=264,BackY=0,BackRight=320,BackEnd=32;
inline bool BackHit(int x,int y){return x>=BackX&&x<BackRight&&y>=BackY&&y<BackEnd;}
struct State{
 Page page=Page::Root;
 int rootCursor=0;
 bool IsRoot() const{return page==Page::Root;}
 bool Enter(Setting action,int& cursor){
  const Page next=Target(action);
  if(!IsRoot()||next==Page::Root)return false;
  rootCursor=cursor;page=next;cursor=0;return true;
 }
 bool Back(int& cursor){
  if(IsRoot())return false;
  page=Page::Root;cursor=rootCursor;return true;
 }
};
}
