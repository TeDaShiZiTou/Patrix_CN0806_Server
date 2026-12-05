#pragma once
#include "wire.h"
#include <winsqlite/winsqlite3.h>
#include <type_traits>

#pragma comment(lib,"winsqlite3.lib")

namespace reborn::lan {
constexpr DWORD restartRecordLimit=20*1024*1024;

class RestartRecord {
    const BYTE* input=nullptr;
    size_t left=0;
public:
    std::vector<BYTE> output;
    RestartRecord()=default;
    RestartRecord(const void* data,size_t size):input((const BYTE*)data),left(size){}
    void append(const void* data,size_t size){
        if(size){const auto* p=(const BYTE*)data;output.insert(output.end(),p,p+size);}
    }
    template<class T> void put(const T& value){static_assert(std::is_trivially_copyable_v<T>);append(&value,sizeof(value));}
    void bytes(const std::vector<BYTE>& value){put((DWORD)value.size());append(value.data(),value.size());}
    bool take(void* data,size_t size){
        if(size>left)return false;
        if(size){memcpy(data,input,size);input+=size;left-=size;}return true;
    }
    template<class T> bool get(T& value){static_assert(std::is_trivially_copyable_v<T>);return take(&value,sizeof(value));}
    bool getBytes(std::vector<BYTE>& value,DWORD limit){
        DWORD size=0;if(!get(size) || size>limit || size>left)return false;
        value.resize(size);return take(value.data(),size);
    }
    bool done()const{return left==0;}
};

class RestartStore {
    sqlite3* db=nullptr;
    sqlite3_stmt* upsert=nullptr;
    sqlite3_stmt* remove=nullptr;
    std::mutex mutex;
    bool exec(const char* sql){return sqlite3_exec(db,sql,nullptr,nullptr,nullptr)==SQLITE_OK;}
public:
    ~RestartStore(){close();}
    void close(){
        sqlite3_finalize(upsert);sqlite3_finalize(remove);upsert=remove=nullptr;
        if(db){sqlite3_close(db);db=nullptr;}
    }
    bool openReadOnly(const std::wstring& path){
        close();
        int count=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,path.c_str(),-1,nullptr,0,nullptr,nullptr);
        if(count<2)return false;std::vector<char> utf8((size_t)count);
        if(WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,path.c_str(),-1,utf8.data(),count,nullptr,nullptr)!=count)return false;
        if(sqlite3_open_v2(utf8.data(),&db,SQLITE_OPEN_READONLY|SQLITE_OPEN_FULLMUTEX,nullptr)!=SQLITE_OK){close();return false;}
        sqlite3_limit(db,SQLITE_LIMIT_LENGTH,restartRecordLimit+4096);return true;
    }
    bool open(const std::wstring& path){
        if(sqlite3_open16(path.c_str(),&db)!=SQLITE_OK)return false;
        sqlite3_limit(db,SQLITE_LIMIT_LENGTH,restartRecordLimit+4096);
        sqlite3_stmt* mode=nullptr;
        const unsigned char* name=nullptr;
        if(sqlite3_prepare_v2(db,"PRAGMA journal_mode=WAL",-1,&mode,nullptr)==SQLITE_OK && sqlite3_step(mode)==SQLITE_ROW)name=sqlite3_column_text(mode,0);
        bool wal=name && !strcmp((const char*)name,"wal");
        sqlite3_finalize(mode);
        return wal && exec("PRAGMA synchronous=NORMAL; PRAGMA wal_autocheckpoint=512;") &&
            exec("CREATE TABLE IF NOT EXISTS restart_v1 (kind INTEGER NOT NULL, key TEXT NOT NULL, value BLOB NOT NULL, PRIMARY KEY(kind,key)) WITHOUT ROWID;") &&
            sqlite3_prepare_v2(db,"INSERT OR REPLACE INTO restart_v1 VALUES(?,?,?)",-1,&upsert,nullptr)==SQLITE_OK &&
            sqlite3_prepare_v2(db,"DELETE FROM restart_v1 WHERE kind=? AND key=?",-1,&remove,nullptr)==SQLITE_OK;
    }
    template<class Load> bool load(Load load){
        sqlite3_stmt* query=nullptr;
        if(sqlite3_prepare_v2(db,"SELECT kind,key,value FROM restart_v1 ORDER BY kind,key",-1,&query,nullptr)!=SQLITE_OK)return false;
        int status=0,count=0;bool ok=true;
        while((status=sqlite3_step(query))==SQLITE_ROW){
            const auto* key=(const char*)sqlite3_column_text(query,1);int keySize=sqlite3_column_bytes(query,1);
            const void* data=sqlite3_column_blob(query,2);int size=sqlite3_column_bytes(query,2);
            if(++count>1024 || !key || keySize<1 || keySize>100 || !data || size<1 || size>restartRecordLimit ||
               !load(sqlite3_column_int(query,0),std::string(key,keySize),RestartRecord(data,size))){ok=false;break;}
        }
        sqlite3_finalize(query);return ok && status==SQLITE_DONE;
    }
    class Write {
        RestartStore& store;
        std::unique_lock<std::mutex> lock;
        bool active,ok;
        bool record(sqlite3_stmt* stmt,int kind,const std::string& key,const RestartRecord* value){
            if(!ok)return false;
            ok=sqlite3_bind_int(stmt,1,kind)==SQLITE_OK &&
                sqlite3_bind_text(stmt,2,key.c_str(),(int)key.size(),SQLITE_STATIC)==SQLITE_OK &&
                (!value || (value->output.size()<=restartRecordLimit &&
                sqlite3_bind_blob(stmt,3,value->output.data(),(int)value->output.size(),SQLITE_STATIC)==SQLITE_OK)) &&
                sqlite3_step(stmt)==SQLITE_DONE;
            sqlite3_reset(stmt);sqlite3_clear_bindings(stmt);return ok;
        }
    public:
        explicit Write(RestartStore& owner):store(owner),lock(owner.mutex),active(store.exec("BEGIN IMMEDIATE")),ok(active){}
        ~Write(){if(active)store.exec("ROLLBACK");}
        bool set(int kind,const std::string& key,const RestartRecord& value){return record(store.upsert,kind,key,&value);}
        bool erase(int kind,const std::string& key){return record(store.remove,kind,key,nullptr);}
        bool commit(){if(!ok || !store.exec("COMMIT"))return false;active=false;lock.unlock();return true;}
    };
};

inline ULONGLONG restartWallMs(){FILETIME time={};GetSystemTimeAsFileTime(&time);return ((ULONGLONG(time.dwHighDateTime)<<32)|time.dwLowDateTime)/10000;}
}
