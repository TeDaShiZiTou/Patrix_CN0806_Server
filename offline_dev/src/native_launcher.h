#pragma once
#include "client_launch_temp.h"

static bool launchOriginalClient(DWORD* clientExit=nullptr) {
    std::wstring root=reborn::rootPath(), executable=root+L"\\Game.exe";
    HANDLE file=CreateFileW(executable.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,0,nullptr);
    if(file==INVALID_HANDLE_VALUE) return false;
    BYTE header[4096]; DWORD read=0;
    bool ok=ReadFile(file,header,sizeof(header),&read,nullptr)!=FALSE; CloseHandle(file);
    auto dos=(IMAGE_DOS_HEADER*)header;
    if(!ok || read<sizeof(IMAGE_DOS_HEADER) || dos->e_magic!=IMAGE_DOS_SIGNATURE || dos->e_lfanew<0 || dos->e_lfanew>(LONG)(read-sizeof(IMAGE_NT_HEADERS32))) return false;
    auto nt=(IMAGE_NT_HEADERS32*)(header+dos->e_lfanew);
    if(nt->Signature!=IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR32_MAGIC) return false;
    DWORD entryRva=nt->OptionalHeader.AddressOfEntryPoint;
    if(!entryRva || entryRva>=nt->OptionalHeader.SizeOfImage) return false;
    ClientLaunchTemp temporary;
    if(!temporary.prepare())return false;
    PROCESS_INFORMATION process={}; STARTUPINFOEXW startup={};startup.StartupInfo.cb=sizeof(startup);
    SIZE_T attributeSize=0;InitializeProcThreadAttributeList(nullptr,2,0,&attributeSize);
    std::vector<BYTE> attributeStorage(attributeSize);
    startup.lpAttributeList=(LPPROC_THREAD_ATTRIBUTE_LIST)attributeStorage.data();
    bool attributeReady=InitializeProcThreadAttributeList(startup.lpAttributeList,2,0,&attributeSize)!=FALSE;
    HANDLE lease=temporary.lease();
    HANDLE job=temporary.job();
    ok=attributeReady && UpdateProcThreadAttribute(startup.lpAttributeList,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                                  &lease,sizeof(lease),nullptr,nullptr)!=FALSE &&
        UpdateProcThreadAttribute(startup.lpAttributeList,0,PROC_THREAD_ATTRIBUTE_JOB_LIST,
                                  &job,sizeof(job),nullptr,nullptr)!=FALSE;
    // Retail's own switch skips the duplicate login-window enumeration.
    // The adapter separately scopes its startup mutex to the client instance.
    std::wstring arguments=L"\""+executable+L"\" -DoubleWindowDis";
    if(ok) ok=CreateProcessW(executable.c_str(),arguments.data(),nullptr,nullptr,TRUE,
                            CREATE_SUSPENDED|CREATE_UNICODE_ENVIRONMENT|EXTENDED_STARTUPINFO_PRESENT,
                            temporary.environment(),root.c_str(),&startup.StartupInfo,&process)!=FALSE;
    if(attributeReady)DeleteProcThreadAttributeList(startup.lpAttributeList);
    if(ok) {
        const char* failStage="ok";
        DWORD failError=0;
#if defined(PATRIX_LAUNCHER_PROBE)
        wchar_t guardDelay[32]={};GetEnvironmentVariableW(L"PATRIX_PROBE_BEFORE_GUARD_MS",guardDelay,32);
        Sleep(wcstoul(guardDelay,nullptr,10));
#endif
        ok=temporary.guard(process.hProcess);
        if(!ok){failStage="guard";failError=GetLastError();}
        CONTEXT context={}; context.ContextFlags=CONTEXT_INTEGER;
        DWORD imageBase=0; SIZE_T count=0;
        if(ok && !GetThreadContext(process.hThread,&context)){ok=false;failStage="init-context";failError=GetLastError();}
        if(ok && (!ReadProcessMemory(process.hProcess,(void*)(context.Ebx+8),&imageBase,4,&count) || count!=4 || !imageBase)){ok=false;failStage="read-imagebase";failError=GetLastError();}
        BYTE saved[2]={}, gate[2]={0xeb,0xfe}; void* entry=(void*)(imageBase+entryRva); DWORD old=0;
        if(ok && (!ReadProcessMemory(process.hProcess,entry,saved,2,&count) || count!=2)){ok=false;failStage="read-entry";failError=GetLastError();}
        if(ok && !VirtualProtectEx(process.hProcess,entry,2,PAGE_EXECUTE_READWRITE,&old)){ok=false;failStage="protect-entry";failError=GetLastError();}
        if(ok && (!WriteProcessMemory(process.hProcess,entry,gate,2,&count) || count!=2)){ok=false;failStage="write-gate";failError=GetLastError();}
        if(ok) {
            FlushInstructionCache(process.hProcess,entry,2);
            if(ResumeThread(process.hThread)==(DWORD)-1){ok=false;failStage="resume-loader";failError=GetLastError();}
        }
        // Wait for the loader to finish before installing the adapter. Only this
        // newly created client's entry point is held; no existing process is touched.
        // Allow up to 15s for cold disk / antivirus / multi-client static DLL load.
        bool atEntry=false;
        const ULONGLONG entryDeadline=GetTickCount64()+15000ULL;
        while(ok && GetTickCount64()<entryDeadline) {
            Sleep(25);
            if(WaitForSingleObject(process.hProcess,0)!=WAIT_TIMEOUT) {
                ok=false; failStage="child-exited-before-entry"; failError=0;
                GetExitCodeProcess(process.hProcess,&failError);
                break;
            }
            if(SuspendThread(process.hThread)==(DWORD)-1) {
                ok=false; failStage="suspend-poll"; failError=GetLastError();
                break;
            }
            context.ContextFlags=CONTEXT_CONTROL;
            if(!GetThreadContext(process.hThread,&context)) {
                ResumeThread(process.hThread);
                ok=false; failStage="poll-context"; failError=GetLastError();
                break;
            }
            atEntry=context.Eip==(DWORD)entry;
            if(atEntry) break;
            if(ResumeThread(process.hThread)==(DWORD)-1) {
                ok=false; failStage="resume-poll"; failError=GetLastError();
                break;
            }
        }
        if(ok && !atEntry){ok=false;failStage="entry-timeout";failError=WAIT_TIMEOUT;}
#if defined(REBORN_PAGE_QA)
        std::wstring dll=root+L"\\RebornPageQA.dll";
#elif defined(REBORN_IME_QA)
        std::wstring dll=root+L"\\RebornImeQA.dll";
#elif defined(REBORN_LOCAL_PVP_QA)
        std::wstring dll=root+L"\\RebornLocalPvPQA.dll";
#elif defined(REBORN_COMMERCE_QA)
        std::wstring dll=root+L"\\RebornCommerceQA.dll";
#else
        std::wstring dll=root+L"\\RebornNative.dll";
#endif
        const SIZE_T dllBytes=(dll.size()+1)*sizeof(wchar_t);
        void* remote=nullptr;
        if(ok) {
            remote=VirtualAllocEx(process.hProcess,nullptr,dllBytes,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
            if(!remote){ok=false;failStage="alloc-dll";failError=GetLastError();}
        }
        if(ok && (!WriteProcessMemory(process.hProcess,remote,dll.c_str(),dllBytes,&count) || count!=dllBytes)) {
            ok=false; failStage="write-dll"; failError=GetLastError();
        }
        auto loadLib=(LPTHREAD_START_ROUTINE)GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"LoadLibraryW");
        if(ok && !loadLib){ok=false;failStage="resolve-loadlibrary";failError=GetLastError();}
        HANDLE thread=nullptr;
        if(ok) {
            thread=CreateRemoteThread(process.hProcess,nullptr,0,loadLib,remote,0,nullptr);
            if(!thread){ok=false;failStage="create-remote-thread";failError=GetLastError();}
        }
        if(thread) {
            DWORD result=0;
            DWORD waited=WaitForSingleObject(thread,30000);
            if(waited!=WAIT_OBJECT_0 || !GetExitCodeThread(thread,&result) || result==0) {
                ok=false;
                failStage=(waited==WAIT_TIMEOUT)?"loadlibrary-timeout":"loadlibrary-failed";
                failError=(waited==WAIT_TIMEOUT)?WAIT_TIMEOUT:GetLastError();
            }
            CloseHandle(thread);
        }
        if(remote && ok) {
            VirtualFreeEx(process.hProcess,remote,0,MEM_RELEASE);
            remote=nullptr;
        }
        if(ok) {
            if(!WriteProcessMemory(process.hProcess,entry,saved,2,&count) || count!=2) {
                ok=false; failStage="restore-entry"; failError=GetLastError();
            } else {
                DWORD ignoredOld=0;
                VirtualProtectEx(process.hProcess,entry,2,old,&ignoredOld);
                FlushInstructionCache(process.hProcess,entry,2);
                context.Eip=(DWORD)entry;
                if(!SetThreadContext(process.hThread,&context)){ok=false;failStage="set-context";failError=GetLastError();}
            }
        }
        if(ok) {
            if(ResumeThread(process.hThread)==(DWORD)-1 || !temporary.running()){ok=false;failStage="resume-start";failError=GetLastError();}
        }
        if(ok) {
            CloseHandle(process.hThread);
            WaitForSingleObject(process.hProcess,INFINITE);
            DWORD exitCode=1;GetExitCodeProcess(process.hProcess,&exitCode);
            if(clientExit)*clientExit=exitCode;
            char logPath[128];sprintf_s(logPath,"offline_dev/analysis/native-client-exit-%lu.log",process.dwProcessId);
            FILE* exitLog=nullptr;fopen_s(&exitLog,logPath,"w");
            if(exitLog){fprintf(exitLog,"pid=%lu exit=0x%08lX\n",process.dwProcessId,exitCode);fclose(exitLog);}
        } else {
            char logPath[128];sprintf_s(logPath,"offline_dev/analysis/native-client-exit-%lu.log",process.dwProcessId);
            FILE* exitLog=nullptr;fopen_s(&exitLog,logPath,"w");
            if(exitLog){fprintf(exitLog,"pid=%lu launch_failed stage=%s err=%lu\n",process.dwProcessId,failStage,failError);fclose(exitLog);}
            TerminateProcess(process.hProcess,1); WaitForSingleObject(process.hProcess,5000); CloseHandle(process.hThread);
        }
        CloseHandle(process.hProcess);
    }
    return ok;
}
