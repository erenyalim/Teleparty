#ifndef ROOM_HPP
#define ROOM_HPP

#include <vector>
#include <string>
#include <mutex>
#include <iostream>
#include <sys/socket.h> 
#include "Common.hpp"

using namespace std;

struct User {
    int socket_fd;      
    string username;    
    bool is_host;       
};

class Room {
public:
    int room_id;
    vector<User> users;    
    string current_video;  
    mutex room_mutex; //sunucumuz Multi-threaded çalıştığı için aynı anda birden fazla istemci users vektörüne erişmeye çalışabilir.     

    Room() {} 

    void add_user(User user) {
        lock_guard<mutex> lock(room_mutex); 
        users.push_back(user);
        cout << "[ODA " << room_id << "] Kullanici eklendi: " << user.username << " (Host: " << user.is_host << ")" << endl;
    }

    // Kullanıcı Çıkarma (Disconnect Yönetimi)
    void remove_user(int socket_fd) {
        lock_guard<mutex> lock(room_mutex);
        // Remove-Erase Idiom (Modern C++ Silme Yöntemi)
        for (auto it = users.begin(); it != users.end(); ) {
            if (it->socket_fd == socket_fd) {
                cout << "[ODA " << room_id << "] Kullanici ayrildi: " << it->username << endl;
                it = users.erase(it);
            } else {
                ++it;
            }
        }
    }

    // Mesajı Herkese Yay (Broadcast)
    void broadcast(Packet packet, int sender_fd) {
        lock_guard<mutex> lock(room_mutex); 

        char buffer[sizeof(Packet)];
        packet.serialize(buffer);

        for (const auto& user : users) {
            // Gönderen kişiye geri yollama (Echo iptali)
            if (user.socket_fd != sender_fd) {
                send(user.socket_fd, buffer, sizeof(Packet), MSG_NOSIGNAL);
            }
        }
    }
    
    // Video Verisini (Payload) Yay
    // Bu fonksiyon Room sınıfına ait olmalı çünkü "Users" listesi burada.
    void broadcast_video_data(const char* data, int size, int sender_fd) {
        lock_guard<mutex> lock(room_mutex);
        
        for (const auto& user : users) {
            if (user.socket_fd != sender_fd) {
                // Büyük veriyi parça parça göndermek TCP için daha sağlıklıdır ama
                // send() fonksiyonu kernel buffer'ı yönettiği için direkt verebiliriz.
                send(user.socket_fd, data, size, MSG_NOSIGNAL);
            }
        }
    }
};

#endif