#pragma once

// Game.exe 472B60 hashes the final 100 bytes using RMCommon RVA 6C70.
// Use local scratch storage: the native export shares a global working buffer.
static DWORD specialIconHash(const std::string& bytes) {
    if(bytes.size()<100 || bytes.size()>4096)return 0;
    DWORD words[28]={};BYTE* buffer=(BYTE*)words;const char* tail=bytes.c_str()+bytes.size()-100;
    for(size_t i=0;i<100 && tail[i];++i){BYTE ch=(BYTE)tail[i];buffer[i]=ch>='a' && ch<='z'?ch-'a'+'A':ch;}
    size_t count=0;while(words[count])++count;
    words[count++]=0x9be74448u;words[count++]=0x66f42c48u;
    DWORD seed=0xf4fa8928u,left=0x37a8470eu,right=0x7758b42bu;
    for(size_t i=0;i<count;++i) {
        seed=(seed<<1)|(seed>>31);DWORD mix=0x267b0b11u^seed;left^=words[i];right^=words[i];
        DWORD factor=((mix+right)|0x02040801u)&0xbfef7fdfu;
        ULONGLONG product=ULONGLONG(left)*factor;
        ULONGLONG total=DWORD(product)+(product>>32)+((product>>32)!=0);
        DWORD nextLeft=DWORD(total)+DWORD(total>>32);
        factor=((mix+left)|0x00804021u)&0x7dfefbffu;product=ULONGLONG(right)*factor;
        ULONGLONG high=(product>>32)*2;
        total=ULONGLONG(DWORD(product))+DWORD(high)+(high>>32);
        right=DWORD(total)+(total>0xffffffffULL?2u:0u);left=nextLeft;
    }
    return left^right;
}
static bool specialCompatibleIcon(std::string& bytes,DWORD& hash) {
    if(bytes.empty() || bytes.size()>4096)return false;
    if(bytes.size()<100) {
        // Add a valid ancillary PNG chunk before IEND, preserving image pixels.
        if(bytes.size()<20 || memcmp(bytes.data(),"\x89PNG\r\n\x1a\n",8) ||
           memcmp(bytes.data()+bytes.size()-12,"\0\0\0\0IEND\xae\x42\x60\x82",12))return false;
        std::string chunk("\0\0\0\x20tEXt",8);chunk+="Reborn";chunk+='\0';chunk.append(25,' ');
        DWORD crc=0xffffffffu;
        for(size_t i=4;i<chunk.size();++i){crc^=(unsigned char)chunk[i];for(int b=0;b<8;++b)crc=(crc>>1)^((crc&1)?0xedb88320u:0);}
        crc^=0xffffffffu;for(int shift=24;shift>=0;shift-=8)chunk+=(char)(crc>>shift);
        bytes.insert(bytes.size()-12,chunk);
    }
    hash=specialIconHash(bytes);return hash!=0;
}
