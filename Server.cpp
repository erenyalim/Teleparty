#include <iostream>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <map>
#include <thread>
#include <mutex>
#include <cstring>

#include "Common.hpp"
#include "Room.hpp"

using namespace std;

class Server
{
private:
    int server_socket_fd;
    int port;

    // Concurrency: Oda listesi kilidi
    mutex server_mutex;

    // DÜZELTME: Map artık 'Room' nesnesi değil, 'Room*' (Pointer) tutuyor.
    // Bu sayede Mutex kopyalama hatasından kurtuluyoruz ve Heap kullanıyoruz.
    map<int, Room *> rooms;

public:
    Server(int _port) : port(_port)
    {
        server_socket_fd = -1;
    }

    // Bu fonksiyon, istenen boyuttaki veri TAMAMEN gelene kadar bekler.
    bool recv_full(int fd, void *buffer, size_t size)
    {
        size_t total_received = 0;
        char *ptr = (char *)buffer;

        while (total_received < size)
        {
            int r = recv(fd, ptr + total_received, size - total_received, 0);
            if (r <= 0)
                return false; // Bağlantı koptu veya hata
            total_received += r;
        }
        return true;
    }

    void start()
    {
        server_socket_fd = socket(AF_INET, SOCK_STREAM, 0);
        if (server_socket_fd == -1)
        {
            perror("Socket hatasi");
            exit(1);
        }

        int opt = 1;
        setsockopt(server_socket_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

        sockaddr_in server_addr;
        memset(&server_addr, 0, sizeof(server_addr));
        server_addr.sin_family = AF_INET;
        server_addr.sin_addr.s_addr = INADDR_ANY;
        server_addr.sin_port = htons(port);

        if (bind(server_socket_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0)
        {
            perror("Bind hatasi");
            exit(1);
        }

        if (listen(server_socket_fd, 10) < 0)
        {
            perror("Listen hatasi");
            exit(1);
        }

        cout << "Server " << port << " portunda baslatildi..." << endl;
        accept_loop();
    }

    void accept_loop()
    {
        while (true)
        {
            sockaddr_in client_addr;
            socklen_t client_len = sizeof(client_addr);
            int client_fd = accept(server_socket_fd, (struct sockaddr *)&client_addr, &client_len);

            if (client_fd < 0)
                continue;

            cout << "Yeni baglanti: " << client_fd << endl;
            thread client_thread(&Server::handle_client, this, client_fd);
            client_thread.detach();
        }
    }

    void handle_client(int client_fd)
    {
        char buffer[sizeof(Packet)];
        int current_room_id = -1;

        while (true)
        {
            // recv_full kullanıyoruz
            if (!recv_full(client_fd, buffer, sizeof(Packet)))
            {
                // Bağlantı koptuysa temizlik yap
                if (current_room_id != -1)
                {
                    lock_guard<mutex> lock(server_mutex);
                    if (rooms.find(current_room_id) != rooms.end())
                    {
                        rooms[current_room_id]->remove_user(client_fd);
                    }
                }
                close(client_fd);
                break;
            }
            // Buraya geldiysek buffer tam doludur, güvenle deserialize edebilirsin.
            Packet packet;
            packet.deserialize(buffer);

            if (packet.type == CMD_CREATE_ROOM || packet.type == CMD_JOIN_ROOM)
            {
                current_room_id = packet.room_id;
            }

            route_packet(packet, client_fd);
        }
    }

    void route_packet(Packet packet, int client_fd)
    {

        // --- ODA OLUŞTURMA ---
        if (packet.type == CMD_CREATE_ROOM)
        {
            lock_guard<mutex> lock(server_mutex);
            int new_room_id = packet.room_id;

            // Eğer oda yoksa, HEAP'te yeni bir oda oluştur (new Room)
            if (rooms.find(new_room_id) == rooms.end())
            {
                Room *new_room = new Room(); // Heap Allocation (Pointer)
                new_room->room_id = new_room_id;
                rooms[new_room_id] = new_room; // Pointer'ı kaydet
                cout << "Oda Olusturuldu ID: " << new_room_id << endl;
            }

            User new_user;
            new_user.socket_fd = client_fd;
            new_user.username = packet.sender_id;
            new_user.is_host = true;

            // Pointer olduğu için '->' kullanıyoruz
            rooms[new_room_id]->add_user(new_user);
        }

        // --- ODAYA KATILMA ---
        else if (packet.type == CMD_JOIN_ROOM)
        {
            lock_guard<mutex> lock(server_mutex);
            if (rooms.find(packet.room_id) != rooms.end())
            {
                User u;
                u.socket_fd = client_fd;
                u.username = packet.sender_id;
                u.is_host = false;
                rooms[packet.room_id]->add_user(u); // Pointer erişimi
            }
            else
            {
                cout << "HATA: Oda bulunamadi ID: " << packet.room_id << endl;
            }
        }

        // --- YAYIN İŞLEMLERİ ---
        else
        {
            if (rooms.count(packet.room_id))
            {
                // Pointer erişimi
                rooms[packet.room_id]->broadcast(packet, client_fd);

                if (packet.payload_size > 0 && packet.type == CMD_VIDEO_DATA)
                {
                    handle_video_payload(client_fd, packet.room_id, packet.payload_size);
                }
            }
        }
    }

    void handle_video_payload(int sender_fd, int room_id, int size)
    {
        // 1. Kova hazırla (Hafıza ayır)
        vector<char> video_buffer(size);

        // 2. recv_full ile tek seferde, eksiksiz doldur
        // "sender_fd'den gelen veriyi, buffer'ın başlangıcına (data), size kadar doldur"
        if (!recv_full(sender_fd, video_buffer.data(), size))
        {
            cout << "HATA: Video verisi eksik geldi veya bağlantı koptu." << endl;
            return; // Veri bozuksa sakın yayınlama, çık.
        }

        // 3. Odaya Yay
        // Not: Burada server_mutex'e gerek yok çünkü rooms pointer'ına sadece okuma yapıyoruz
        // ve broadcast_video_data kendi içinde mutex kullanıyor (Room.hpp içinde).
        if (rooms.count(room_id))
        {
            rooms[room_id]->broadcast_video_data(video_buffer.data(), size, sender_fd);
        }
    }
};

int main()
{
    Server server(8080);
    server.start();
    return 0;
}