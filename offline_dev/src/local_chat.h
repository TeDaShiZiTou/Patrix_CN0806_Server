#pragma once
#include "local_pvp.h"

namespace reborn { namespace chat {
constexpr DWORD version=1, historySize=128;
using Message=lan::ChatMessage;
struct Bus { DWORD version; ULONGLONG sequence; Message messages[historySize]; };
inline bool accepts(const Message& m,DWORD pid,DWORD user,ULONGLONG room,DWORD team=0) {
    if(m.pid==pid)return false; // Retail already displays the sender's line.
    if(m.channel==4)return m.target==user;
    if(m.channel==1)return room!=0 && m.room==room;
    if(m.channel==8)return team!=0 && m.room==team;
    return m.channel==0 || m.channel==5;
}
class Client {
    pvp::Shared<Bus> shared;
    ULONGLONG cursor=0;
public:
    bool open(const std::wstring& name=L"Chat.v1") {
        if(!shared.data && !shared.open(name))return false;
        if(!shared.lock())return false;
        bool ok=!shared.data->version || shared.data->version==version;
        if(ok){shared.data->version=version;cursor=shared.data->sequence;}
        shared.unlock();return ok;
    }
    bool publish(Message message) {
        if(!shared.data || !shared.lock())return false;
        bool ok=shared.data->version==version;
        if(ok) {
            message.name[_countof(message.name)-1]=0;message.body[_countof(message.body)-1]=0;
            message.sequence=++shared.data->sequence;
            shared.data->messages[message.sequence%historySize]=message;
        }
        shared.unlock();return ok;
    }
    std::vector<Message> receive(DWORD pid,DWORD user,ULONGLONG room,DWORD team=0) {
        std::vector<Message> result;
        if(!shared.data || !shared.lock())return result;
        if(shared.data->version==version) {
            ULONGLONG last=shared.data->sequence;
            if(last>cursor && last-cursor>historySize)cursor=last-historySize;
            while(cursor<last) {
                const auto& m=shared.data->messages[++cursor%historySize];
                if(m.sequence==cursor && accepts(m,pid,user,room,team))result.push_back(m);
            }
        }
        shared.unlock();return result;
    }
};
} }
