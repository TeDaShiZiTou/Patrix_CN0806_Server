#pragma once
#include "d3d9_capture_qa.h"
#ifdef REBORN_LOCAL_PVP_QA
[[maybe_unused]] static bool qaPvPCapture(const char* label) {
    char directory[MAX_PATH]={};if(!GetEnvironmentVariableA("REBORN_QA_PVP_CAPTURE",directory,sizeof(directory))){qaLogD3D9CaptureSkip(dx9Log,label,"output_directory",ERROR_ENVVAR_NOT_FOUND);return false;}
    char path[MAX_PATH];sprintf_s(path,"%s/frame-%lu-%s.bmp",directory,GetCurrentProcessId(),label);
    return qaCaptureD3D9(dx9Log,qaCaptureDevice,label,[&](FILE** file){return fopen_s(file,path,"wb");});
}
#endif
