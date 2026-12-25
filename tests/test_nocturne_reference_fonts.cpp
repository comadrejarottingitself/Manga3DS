#include "visual/nocturne_reference_fonts.h"
#include <cassert>
#include <cstdio>
#include <algorithm>
#include <initializer_list>
int main(){const ink::Font* fs[]={&nocturne_reference_fonts::hero35,&nocturne_reference_fonts::wordmark22,&nocturne_reference_fonts::section26,&nocturne_reference_fonts::author11,&nocturne_reference_fonts::label10,&nocturne_reference_fonts::tab9,&nocturne_reference_fonts::ui11,&nocturne_reference_fonts::tiny9,&nocturne_reference_fonts::status10,&nocturne_reference_fonts::meta8,&nocturne_reference_fonts::action13};assert(ink::glyphIndex(0x0401)==111&&ink::glyphIndex(0x0451)==176&&ink::glyphIndex(0xE1)==95&&ink::glyphIndex('A')==33);unsigned long total=0;for(auto f:fs){int sz=f->height*f->stride;assert(sz>0&&f->advance[0]>0);for(int g=1;g<177;++g){assert(f->advance[g]>0);auto b=f->alpha+g*sz;assert(*std::max_element(b,b+sz)>0);}total+=177*(sz+1);}std::printf("PASS: 11 native fonts, 1936 nonspace glyphs, %lu bytes bitmap+metrics\n",total);}
