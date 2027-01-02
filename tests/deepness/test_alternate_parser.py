#!/usr/bin/env python3
"""Actual provider-association reader and parser under ASan/UBSan."""
from pathlib import Path
import tempfile,subprocess,os
root=Path(__file__).resolve().parents[2]
src=(root/'source/manga.cpp').read_text();i=src.index('static const size_t kMaxMetadataBytes');j=src.index('// Compare a small expected',i)
home=(root/'include/manga_home.inc').read_text();a=home.index('enum class WorkRead03');b=home.index('struct AlternateSnapshot03',a)
headers=r'''
#include <string>
#include <vector>
#include <cstdio>
#include <cstdint>
#include <cerrno>
#include <algorithm>
#include <sys/stat.h>
#include <cassert>
#include <fstream>
#include <iostream>
#include "shared/network_buffer_guard.h"
using namespace std;
using List=vector<string>;
static string path(const string&name){return name;}
'''
missing=next(x for x in src.splitlines() if x.startswith('static bool metadataMissing15('))
# The forward declaration is not called by the isolated parser.
test=r'''
static void fixture(const string&s){ofstream o("pairs",ios::binary|ios::trunc);o<<s;}
int main(){
 string raw;List rows;const string a="https://"+string(1016,'a'),b="https://"+string(1016,'b'),line=a+"\t"+b;
 fixture(line+"\r\n");assert(readAlternateFile03("pairs",raw,rows)==WorkRead03::Valid&&rows.size()==1&&rows[0]==line);
 fixture(line);assert(readAlternateFile03("pairs",raw,rows)==WorkRead03::Valid&&rows.size()==1);
 fixture(line+"\n"+string(200000,'x')+"\tbroken\n"+line+"\n");assert(readAlternateFile03("pairs",raw,rows)==WorkRead03::Invalid&&rows.size()==2);
 fixture(a+"x\t"+b+"\n");assert(readAlternateFile03("pairs",raw,rows)==WorkRead03::Invalid&&rows.empty());
 fixture(a+"\t"+b+"\textra\n");assert(readAlternateFile03("pairs",raw,rows)==WorkRead03::Invalid&&rows.empty());
 fixture("https://x \t"+b+"\n");assert(readAlternateFile03("pairs",raw,rows)==WorkRead03::Invalid&&rows.empty());
 string many;for(int n=0;n<1000;n++)many+=line+"\r\n";fixture(many);assert(readAlternateFile03("pairs",raw,rows)==WorkRead03::Valid&&rows.size()==1000);
 fixture(many+"a\tb\n");assert(readAlternateFile03("pairs",raw,rows)==WorkRead03::Invalid&&rows.size()==1000);
 fixture(string(kAltPairFileCap03+1,'z'));assert(readAlternateFile03("pairs",raw,rows)==WorkRead03::Unavailable&&rows.empty());
 fixture(line+"\n");string().swap(raw);network_buffer_guard::TestAvailableBytes().store(network_buffer_guard::kSpareHeapBytes);assert(readAlternateFile03("pairs",raw,rows)==WorkRead03::Unavailable&&rows.empty());
 network_buffer_guard::TestAvailableBytes().store(UINT64_MAX);assert(readAlternateFile03("pairs",raw,rows)==WorkRead03::Valid&&rows.size()==1);
 remove("pairs");assert(readAlternateFile03("pairs",raw,rows)==WorkRead03::Missing&&rows.empty());
 puts("PASS actual alternate parser: 1000 max-length rows, malformed salvage, CRLF, exact missing/unavailable states and low heap");
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'t.cpp').write_text(headers+src[i:j]+"\n"+missing+"\n"+home[a:b]+test)
 subprocess.run(['g++','-std=c++11','-O1','-g','-fsanitize=address,undefined','-no-pie','-DMANGA_NETWORK_BUFFER_TEST','-I'+str(root/'include'),str(p/'t.cpp'),'-o',str(p/'t')],check=True)
 subprocess.run([str(p/'t')],cwd=p,env={**os.environ,'ASAN_OPTIONS':'detect_leaks=0'},check=True)
