#ifndef COMMON_HPP  // <--- Hata burada görünüyordu
#define COMMON_HPP

#include <iostream>
#include <cstring> 
#include <vector>

using namespace std;

// --- PROTOKOL TANIMLARI ---

enum PacketType {
    CMD_LOGIN,          
    CMD_CREATE_ROOM,    
    CMD_JOIN_ROOM,      
    CMD_CHAT,           
    CMD_VIDEO_CONTROL,  
    CMD_VIDEO_DATA,     
    CMD_EMOTE,          
    CMD_ERROR           
};

enum VideoAction {
    ACT_PLAY,
    ACT_PAUSE,
    ACT_SEEK
};

// Ağ Paketi (Stack Dostu & Sıkıştırılmış)
#pragma pack(push, 1) 
struct Packet {
    int type;               
    int action;             
    double timestamp;       
    int room_id;            
    int emote_id;           
    char sender_id[32];     
    char message[128];      
    int payload_size;       

    Packet() {
        memset(this, 0, sizeof(Packet)); 
    }

    void serialize(char* buffer) {
        memcpy(buffer, this, sizeof(Packet));
    }

    void deserialize(const char* buffer) {
        memcpy(this, buffer, sizeof(Packet));
    }
};
#pragma pack(pop)

#endif 