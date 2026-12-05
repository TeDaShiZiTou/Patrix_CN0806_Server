#pragma once
#include "wire.h"
#include "../src/local_pvp.h"
#include <array>

namespace reborn::lan {
// Caller holds the broker's lobby mutex. Recipients are captured at send time,
// then checked against the current room at poll time so joins have no backlog.
class RoomChatHistory {
    static constexpr size_t capacity=128;
    struct Entry { ChatMessage message={}; DWORD recipients[maxPvpPlayers]={}; };
    std::array<Entry,capacity> history={};
    ULONGLONG sequence_=0;
    static const pvp::Room* roomFor(const pvp::Lobby& lobby,DWORD identity) {
        for(const auto& room:lobby.rooms)if(room.id)
            for(const auto& member:room.members)if(member.pid==identity)return &room;
        return nullptr;
    }
    static ULONGLONG token(const pvp::Room& room){return (ULONGLONG(room.owner)<<32)|room.id;}
public:
    ULONGLONG sequence() const{return sequence_;}
    template<class Record> void checkpoint(Record& r)const{r.put(sequence_);r.put(history);}
    template<class Record> bool restore(Record& r){return r.get(sequence_) && r.get(history);}
    bool publish(const pvp::Lobby& lobby,DWORD identity,const ChatMessage& input) {
        const auto* room=roomFor(lobby,identity);
        if(!room || input.channel!=1 || input.target || input.room!=token(*room))return false;
        size_t length=0;while(length<_countof(input.body) && input.body[length])++length;
        if(!length || length==_countof(input.body))return false;
        for(size_t i=length+1;i<_countof(input.body);++i)if(input.body[i])return false;
        const pvp::Member* sender=nullptr;
        for(const auto& member:room->members)if(member.pid==identity)sender=&member;
        if(!sender || input.sender!=sender->id || sequence_==~ULONGLONG(0))return false;
        Entry entry={};entry.message=input;
        entry.message.sequence=++sequence_;entry.message.pid=identity;
        memcpy(entry.message.name,sender->name,sizeof(sender->name));
        entry.message.name[sizeof(entry.message.name)-1]=0;
        for(int i=0;i<maxPvpPlayers;++i)entry.recipients[i]=room->members[i].pid;
        history[sequence_%capacity]=entry;
        return true;
    }
    std::vector<ChatMessage> poll(const pvp::Lobby& lobby,DWORD identity,ULONGLONG& cursor) const {
        std::vector<ChatMessage> result;
        const auto* room=roomFor(lobby,identity);
        if(sequence_>cursor && sequence_-cursor>capacity)cursor=sequence_-capacity;
        while(cursor<sequence_) {
            const auto& entry=history[++cursor%capacity];
            if(!room || entry.message.sequence!=cursor || entry.message.pid==identity || entry.message.room!=token(*room))continue;
            for(DWORD recipient:entry.recipients)if(recipient==identity){result.push_back(entry.message);break;}
        }
        return result;
    }
};
}
