// Disposable CLI exercising the production mailbox with genuine account leases.
// No Game.exe or rendering library is loaded by this executable.
#include "native_backend.cpp"
#include <psapi.h>

static void require(bool ok,const char* label) {
    if(!ok){fprintf(stderr,"FAIL %s error=%lu\n",label,GetLastError());ExitProcess(2);}
}
static void memory(const char* label) {
    PROCESS_MEMORY_COUNTERS_EX m={};m.cb=sizeof(m);
    require(GetProcessMemoryInfo(GetCurrentProcess(),(PROCESS_MEMORY_COUNTERS*)&m,sizeof(m))!=0,"process memory");
    printf("MEM %s private=%llu peak_private=%llu peak_working=%llu working=%llu\n",label,(unsigned long long)m.PrivateUsage,
        (unsigned long long)m.PeakPagefileUsage,(unsigned long long)m.PeakWorkingSetSize,(unsigned long long)m.WorkingSetSize);fflush(stdout);
}
int wmain(int argc,wchar_t** argv) {
    require(argc>=5,"arguments: root account recipient seed|send|inspect [count] [event]");
    require(wcslen(argv[1])<_countof(root),"root length");wcscpy_s(root,argv[1]);
    game=(BYTE*)VirtualAlloc(nullptr,0x200000,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);require(game!=nullptr,"isolated globals");
    require(loadAccount(ansi(argv[2])),"load leased account");
    if(!characterCreated)require(createAccountCharacter(ansi(argv[2]),77,150179999),"create fixture character");
    memory("loaded");
    if(!wcscmp(argv[4],L"seed")) {
        require(argc==6 && specialState.sentMail.empty(),"empty seed account");
        NativeAccountRecord target;DWORD count=wcstoul(argv[5],nullptr,10);
        require(specialFindAccount(0,ansi(argv[3]),target) && count<=4096,"seed limits");
        for(DWORD n=0;n<count;++n){NativeMail m;m.serial=n+1;m.id=(localUserId*16777619u)^m.serial^0x40000000u;
            if(!m.id)m.id=1;m.to=target.id;m.time=1700000000+n;
            m.recipient=target.name;m.subject="Maximum subject "+std::to_string(localUserId)+" "+std::to_string(n)+" ";m.subject.resize(128,'s');
            m.body="Maximum body "+std::to_string(localUserId)+" "+std::to_string(n)+"\r\n:=, ";m.body.resize(4096,'b');
            specialState.sentMail.push_back(std::move(m));}
        specialState.nextMail=count+1;require(saveAccount(),"save full-length seed");
        printf("SEEDED user=%lu count=%lu\n",localUserId,count);memory("seeded");
    }else if(!wcscmp(argv[4],L"send-files")) {
        require(argc==7,"subject and body files");
        auto read=[](const wchar_t* path){FILE* file=nullptr;require(_wfopen_s(&file,path,L"rb")==0 && file,"open mail text");
            std::string text;char data[1024];size_t n;while((n=fread(data,1,sizeof(data),file))!=0)text.append(data,n);
            require(!ferror(file),"read complete mail text");fclose(file);return text;};
        auto subject=read(argv[5]),body=read(argv[6]);
        require(specialSendMail(ansi(argv[3]),subject,body),"commit exact text mail");
        require(specialState.sentMail.back().subject==subject && specialState.sentMail.back().body==body,"stored exact subject and body");
        printf("TEXT_SENT id=%lu subject=%u body=%u\n",specialState.sentMail.back().id,(unsigned)subject.size(),(unsigned)body.size());memory("text_sent");
    }else if(!wcscmp(argv[4],L"reject-full")) {
        require(specialState.sentMail.size()==4096,"full outgoing fixture");auto before=specialState.nextMail;
        require(!specialSendMail(ansi(argv[3]),"Must remain rejected","Full sender does not gain a slot when recipient deletes"),"reject full sender");
        require(specialState.sentMail.size()==4096 && specialState.nextMail==before,"rejection retains outgoing serial and count");
        printf("FULL_REJECTED count=4096 serial=%lu\n",before);memory("full_rejected");
    }else if(!wcscmp(argv[4],L"send")) {
        require(argc==7,"send count and shared event");DWORD count=wcstoul(argv[5],nullptr,10);
        HANDLE event=OpenEventW(SYNCHRONIZE,FALSE,argv[6]);require(event!=nullptr,"open shared barrier");
        printf("READY user=%lu\n",localUserId);fflush(stdout);
        require(WaitForSingleObject(event,30000)==WAIT_OBJECT_0,"send barrier");CloseHandle(event);
        DWORD accepted=0;for(DWORD n=0;n<count;++n){
            std::string subject="Concurrent "+std::to_string(localUserId)+" "+std::to_string(n);
            printf("SEND_START n=%lu tick=%llu\n",n,GetTickCount64());fflush(stdout);
            bool ok=specialSendMail(ansi(argv[3]),subject,"Concurrent body :=,\r\n"+std::to_string(n));
            printf("SEND n=%lu ok=%d serial=%lu id=%lu tick=%llu\n",n,ok?1:0,specialState.nextMail,
                ok?specialState.sentMail.back().id:0,GetTickCount64());fflush(stdout);if(ok)++accepted;}
        printf("SENT accepted=%lu requested=%lu\n",accepted,count);require(accepted==count,"all concurrent sends committed");
        memory("sent");
    }else if(!wcscmp(argv[4],L"profile")) {
        for(bool full:{false,true,true}){auto begin=GetTickCount64();auto accounts=specialAccounts(full);
            printf("PROFILE full=%d accounts=%u milliseconds=%llu\n",full?1:0,(unsigned)accounts.size(),GetTickCount64()-begin);memory("profiled");}
    }else if(!wcscmp(argv[4],L"inspect")) {
        auto begin=GetTickCount64();auto incoming=specialIncomingMail();memory("merged");
        std::set<DWORD> ids;unsigned maxText=0;
        for(const auto& m:incoming){require(ids.insert(m.mail.id).second,"unique merged mail ID");
            if(m.mail.subject.size()==128 && m.mail.body.size()==4096)++maxText;}
        printf("MERGED count=%u unique=%u maximum=%u milliseconds=%llu\n",(unsigned)incoming.size(),(unsigned)ids.size(),maxText,GetTickCount64()-begin);fflush(stdout);
        auto* reply=specialMailList();auto* rows=field<BYTE*>(reply,36);auto* end=field<BYTE*>(reply,40);
        require((size_t)(end-rows)==incoming.size()*156,"complete native response");
        for(unsigned n=0;n<incoming.size();++n){auto* row=rows+n*156;const auto& m=incoming[n];
            require(field<DWORD>(row,140)==m.mail.id && field<DWORD>(row,92)==m.from && field<DWORD>(row,124)==localUserId &&
                readText(row+36)==m.mail.subject && readText(row+64)==m.mail.body,"exact native row text and identities");}
        printf("VECTOR exact=%u\n",(unsigned)incoming.size());memory("native_response");
    }else require(false,"unknown command");
    accountLease.release();return 0;
}
