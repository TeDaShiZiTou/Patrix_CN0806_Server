#pragma once
#include "wire.h"
#include <array>
#include <algorithm>
#include <map>

namespace reborn::lan {
// The broker's lobby mutex guards registrations and messages. A connection's
// account ID is fixed after registration; recipients retain connection identity.
class SocialChatHistory {
    static constexpr size_t capacity=128,maxPeers=64;
    struct Entry { ChatMessage message={}; std::vector<DWORD> recipients; };
    std::array<Entry,capacity> history={};
    std::map<DWORD,ChatRegistration> peers;
    std::map<DWORD,FriendsRegistration> friendships;
    ULONGLONG sequence_=0;
    static bool blocked(const ChatRegistration& peer,DWORD id) {
        return std::binary_search(peer.blocked,peer.blocked+peer.blockedCount,id);
    }
    static bool valid(const ChatRegistration& value) {
        if(!value.peer.id || value.peer.id>=0x80000000u || value.peer.sex>65535 || !value.peer.name[0] || !memchr(value.peer.name,0,sizeof(value.peer.name)) || value.blockedCount>512)return false;
        size_t length=strlen(value.peer.name);
        for(size_t i=length+1;i<sizeof(value.peer.name);++i)if(value.peer.name[i])return false;
        for(DWORD i=0;i<value.blockedCount;++i)if(!value.blocked[i] || value.blocked[i]==value.peer.id || (i && value.blocked[i]<=value.blocked[i-1]))return false;
        for(DWORD i=value.blockedCount;i<512;++i)if(value.blocked[i])return false;
        return true;
    }
public:
    bool registration(DWORD identity,ChatRegistration& value)const{
        auto found=peers.find(identity);if(found==peers.end())return false;value=found->second;return true;
    }
    bool mailAllowed(DWORD sender,DWORD target)const{
        for(const auto& entry:peers){const auto& r=entry.second;
            if((r.peer.id==sender && blocked(r,target)) || (r.peer.id==target && blocked(r,sender)))return false;}
        return true;
    }
    ULONGLONG sequence() const{return sequence_;}
    bool friendsRegistration(DWORD identity,FriendsRegistration& value)const{
        auto found=friendships.find(identity);if(found==friendships.end())return false;value=found->second;return true;
    }
    template<class Record> void checkpoint(Record& r)const{
        r.put(sequence_);for(const auto& entry:history){r.put(entry.message);r.put((DWORD)entry.recipients.size());for(auto id:entry.recipients)r.put(id);}
    }
    template<class Record> bool restore(Record& r){
        if(!r.get(sequence_))return false;
        for(auto& entry:history){DWORD count=0;if(!r.get(entry.message) || !r.get(count) || count>maxPeers)return false;
            entry.recipients.resize(count);for(auto& id:entry.recipients)if(!r.get(id))return false;
        }
        return true;
    }
    bool registerPeer(DWORD identity,const ChatRegistration& value,ULONGLONG& cursor) {
        if(!identity || !valid(value))return false;
        auto existing=peers.find(identity);
        if(existing!=peers.end() && existing->second.peer.id!=value.peer.id)return false;
        for(const auto& entry:peers)if(entry.first!=identity && entry.second.peer.id==value.peer.id)return false;
        if(existing==peers.end()){
            if(peers.size()>=maxPeers)return false;
            cursor=sequence_; // Login never replays messages from before registration.
        }
        peers[identity]=value;return true;
    }
    void disconnect(DWORD identity){peers.erase(identity);friendships.erase(identity);}
    bool registerFriends(DWORD identity,const FriendsRegistration& value) {
        auto owner=peers.find(identity);
        if(owner==peers.end() || value.count>512 || (value.partnerKind!=1 && value.partnerKind!=2))return false;
        for(DWORD i=0;i<value.count;++i)
            if(!value.friends[i] || value.friends[i]>=0x80000000u || value.friends[i]==owner->second.peer.id ||
               (i && value.friends[i]<=value.friends[i-1]) || blocked(owner->second,value.friends[i]))return false;
        for(DWORD i=value.count;i<512;++i)if(value.friends[i])return false;
        if(value.partner && !std::binary_search(value.friends,value.friends+value.count,value.partner))return false;
        friendships[identity]=value;return true;
    }
    bool friendsDirectory(DWORD identity,std::vector<BuddyPeer>& result) const {
        result.clear();auto viewer=peers.find(identity);if(viewer==peers.end())return false;
        for(const auto& entry:peers){
            BuddyPeer row={};row.peer=entry.second.peer;
            row.blockedYou=blocked(entry.second,viewer->second.peer.id)?1u:0u;
            auto state=friendships.find(entry.first);
            if(state!=friendships.end()){
                const auto& value=state->second;
                row.followsYou=!row.blockedYou && std::binary_search(value.friends,value.friends+value.count,viewer->second.peer.id)?1u:0u;
                row.partnerKind=row.followsYou && value.partner==viewer->second.peer.id?value.partnerKind:0;
            }
            result.push_back(row);
        }
        return true;
    }
    std::vector<ChatPeer> directory() const {
        std::vector<ChatPeer> result;for(const auto& entry:peers)result.push_back(entry.second.peer);return result;
    }
    bool publish(DWORD identity,const ChatMessage& input) {
        auto sender=peers.find(identity);
        if(sender==peers.end() || input.sender!=sender->second.peer.id || input.room ||
           !(input.channel==0 || input.channel==4 || input.channel==5) ||
           (input.channel==4?(!input.target || input.target==input.sender):input.target!=0))return false;
        size_t length=0;while(length<_countof(input.body) && input.body[length])++length;
        if(!length || length==_countof(input.body) || sequence_==~ULONGLONG(0))return false;
        for(size_t i=length+1;i<_countof(input.body);++i)if(input.body[i])return false;
        Entry entry={};entry.message=input;entry.message.pid=identity;
        memcpy(entry.message.name,sender->second.peer.name,sizeof(entry.message.name));
        for(const auto& peer:peers){
            if(peer.first==identity || (input.channel==4 && peer.second.peer.id!=input.target))continue;
            if(blocked(peer.second,input.sender) || (input.channel==4 && blocked(sender->second,peer.second.peer.id)))continue;
            entry.recipients.push_back(peer.first);
        }
        if(input.channel==4 && entry.recipients.empty())return false;
        entry.message.sequence=++sequence_;history[sequence_%capacity]=std::move(entry);return true;
    }
    std::vector<ChatMessage> poll(DWORD identity,ULONGLONG& cursor) const {
        std::vector<ChatMessage> result;auto recipient=peers.find(identity);
        if(sequence_>cursor && sequence_-cursor>capacity)cursor=sequence_-capacity;
        while(cursor<sequence_){
            const auto& entry=history[++cursor%capacity];
            if(recipient==peers.end() || entry.message.sequence!=cursor ||
               std::find(entry.recipients.begin(),entry.recipients.end(),identity)==entry.recipients.end() ||
               blocked(recipient->second,entry.message.sender))continue;
            auto sender=peers.find(entry.message.pid);
            if(sender==peers.end() || (entry.message.channel==4 && blocked(sender->second,recipient->second.peer.id)))continue;
            result.push_back(entry.message);
        }
        return result;
    }
};
}
