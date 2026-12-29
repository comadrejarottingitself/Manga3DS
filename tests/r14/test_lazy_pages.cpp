#include "manga_parse.h"
#include <cassert>
#include <iostream>
using namespace m3;
int main(){
 assert(pages("<img class='js-page' data-src='data:image/gif;base64,abc' data-original='https://cdn.invalid/p1.jpg'>",P)==List({"https://cdn.invalid/p1.jpg"}));
 assert(pages("<img class='js-page' src='https://cdn.invalid/placeholder.png' data-srcset='  https://cdn.invalid/p2.jpg 1x, https://cdn.invalid/p2large.jpg 2x'>",P)==List({"https://cdn.invalid/p2.jpg"}));
 assert(pages("<img class='js-page' data-src='javascript:bad' data-lazy-src='//cdn.invalid/p3.jpg?a=1&amp;b=2'>",P)==List({"https://cdn.invalid/p3.jpg?a=1&b=2"}));
 assert(pages("<img alt='Page 4' src='https://cdn.invalid/p4.jpg'>",P)==List({"https://cdn.invalid/p4.jpg"}));
 assert(pages("<img class='js-page' src='data:image/gif;base64,abc' srcset='  https://cdn.invalid/p5.jpg 1x'>",P)==List({"https://cdn.invalid/p5.jpg"}));
 assert(pages("<img class='js-page' data-src='http://bad.invalid/p6.jpg' src='javascript:bad'>",P).empty());
 assert(pages("<img src='https://cdn.invalid/ad.jpg'>",P).empty());
 assert(pages("<img class='js-page' data-src='/p7.jpg'><img class='js-page' data-src='/p7.jpg'>",P)==List({P+"/p7.jpg"}));
 assert(pages("var thzq=['https://cdn.invalid/p8.jpg'];",K)==List({"https://cdn.invalid/p8.jpg"}));
 std::cout<<"9 lazy page fixtures passed\n";
}
