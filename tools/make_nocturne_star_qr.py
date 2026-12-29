#!/usr/bin/env python3
"""Generate the static, offline, optional GitHub repository QR (ReportLab)."""
from reportlab.graphics.barcode import qrencoder
from pathlib import Path
url='https://github.com/comadrejarottingitself/Manga3DS'
q=qrencoder.QRCode(None,qrencoder.QRErrorCorrectLevel.M)
q.addData(url);q.make()
n=q.getModuleCount();assert n<=33
lines=['#pragma once','#include <cstdint>','// Offline QR for the exact public Manga3DS GitHub repository.','namespace nocturne_star_qr {',f'constexpr int Width={n};',f'constexpr const char* Url="{url}";','static constexpr uint8_t Modules[Width][Width]={']
for y in range(n):
    lines.append('{'+','.join('1' if q.isDark(y,x) else '0' for x in range(n))+'},')
lines+=['};','}']
(Path(__file__).resolve().parents[1]/'include/visual/nocturne_star_qr.h').write_text('\n'.join(lines)+'\n')
