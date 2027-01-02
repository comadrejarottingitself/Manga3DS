#!/usr/bin/env python3
"""Exercise the actual production bounded metadata read under ASan/UBSan."""
from pathlib import Path
import tempfile, subprocess, os
root = Path(__file__).resolve().parents[2]
src = (root / "source/manga.cpp").read_text()
i = src.index("static const size_t kMaxMetadataBytes")
j = src.index("// Compare a small expected", i)
headers = """#include <string>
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
"""
test = r'''int main(){
 const string name="aux-read-fixture"; const string content(300000,'X');
 {ofstream o(name,ios::binary|ios::trunc);o<<content;}
 string out;network_buffer_guard::TestAvailableBytes().store(4*1024*1024+100);
 assert(!readAllText(name,out,300000)&&out.empty());
 network_buffer_guard::TestAvailableBytes().store(UINT64_MAX);
 assert(!readAllText(name,out,299999)&&out.empty());
 assert(readAllText(name,out,300000)&&out==content);
 remove(name.c_str());assert(!readAllText(name,out,300000)&&out.empty());
 puts("PASS actual bounded read rejects low heap and oversized data, recovers on retry");
}'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d); (p/"test.cpp").write_text(headers+src[i:j]+test)
 subprocess.run(["g++","-std=c++11","-O1","-fsanitize=address,undefined","-no-pie","-DMANGA_NETWORK_BUFFER_TEST","-I"+str(root/"include"),str(p/"test.cpp"),"-o",str(p/"test")],check=True)
 subprocess.run([str(p/"test")],cwd=p,env={**os.environ,"ASAN_OPTIONS":"detect_leaks=0"},check=True)
