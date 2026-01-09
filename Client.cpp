#include <iostream>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <thread>
#include <vector>
#include <cstring>
#include <mutex>

#include "Common.hpp"
#include "VideoStreamer.hpp"

using namespace std;

class Client
{

private:
    int socket_fd;
    string username;
    bool is_running;

    VideoStreamer streamer;
    thread receiver_thread;

    // therad için veriler
    mutex frame_mutex;        // Kilit (Posta kutusu anahtarı)
    Mat last_received_frame;  // Son gelen resim, mat = matris gelen resmin boyutu 640*360
    bool new_frame_available; // Bayrak (Yeni posta var mı?)

public:
    Client()
    {
        socket_fd = -1; // Linuxte geçersiz soket değeri -1 hiçbir soket değeri negatif olamaz
        is_running = false;
        new_frame_available = false;
    }

    // Bu fonksiyon, istenen boyuttaki veri tamamen gelene kadar bekler.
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

    bool connect_to_server(string ip, int port)
    {
        socket_fd = socket(AF_INET, SOCK_STREAM, 0); // AF_INET: IPv4, SOCK_STREAM: TCP 0: Protokol rastegele TCP için 0
        if (socket_fd == -1)
            return false;

        // Adres yapısı oluşturma
        sockaddr_in server_addr; // IP adresini ve port numarasını tutan yapı
        server_addr.sin_family = AF_INET;
        server_addr.sin_port = htons(port);                  // htons: Port numarasını pcde ters tutar bu yüzden ağ için doğru hale getirir.
        server_addr.sin_addr.s_addr = inet_addr(ip.c_str()); // inet_addr: Dize IP adresini binary forma çevirir

        if (connect(socket_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0)
        {
            return false;
        }

        cout << "BAŞARILI : Sunucuya bağlandı!" << endl;
        is_running = true;
        receiver_thread = thread(&Client::receive_loop, this); // Arka plan işçisini başlatır.
        return true;
    }

    void send_packet(Packet &p)
    {

        strncpy(p.sender_id, username.c_str(), 31); // gönderen etiketi ve kullanıcı adı
        char buffer[sizeof(Packet)];                // paket boyutu kadar buffer
        p.serialize(buffer);                        // packeti tek tek byte dizisine çevir
        send(socket_fd, buffer, sizeof(Packet), MSG_NOSIGNAL); // hangi bağlantıya, buffer, boyut, bayrak
    }

    // Arka plan işçisi (Sadece veri alır ve kutuya koyar)
    void receive_loop()
    {
        char buffer[sizeof(Packet)];
        while (is_running)
        {
            if (!recv_full(socket_fd, buffer, sizeof(Packet)))
            {
                cout << "Sunucu bağlantısı koptu!" << endl;
                is_running = false;
                break;
            }
            Packet p;
            p.deserialize(buffer); // byte dizisinden pakete çevir

            if (p.type == CMD_VIDEO_DATA && p.payload_size > 0)
            {
                
                vector<uchar> video_data(p.payload_size);

                if (!recv_full(socket_fd, video_data.data(), p.payload_size))
                {
                    break; 
                }
                

                // 1. Resmi Çöz (Decode)
                Mat frame = streamer.decode_frame(video_data);

                // 2. Resmi Posta Kutusuna Koy (Kilitli Bölge)
                if (!frame.empty())
                {
                    lock_guard<mutex> lock(frame_mutex); // Kilitle
                    last_received_frame = frame;         // Koy
                    new_frame_available = true;          // Bayrağı kaldır
                } // Kilit açıldı
            }
        }
    }

    // Ekrana basma
    void run()
    {
        cout << "Kullancı adınızı girin :  ";
        cin >> username;

        bool is_host = (username == "admin");
        Packet p;
        p.room_id = 0;

        // Yayıncı ise
        if (is_host)
        {
            p.type = CMD_CREATE_ROOM;
            cout << ">>> YÖNETİCİ : Oda oluşturuluyor.  <<<" << endl;
            if (!streamer.load_video("test_video.mp4"))
            {
                cout << "HATA: Video bulunamadı!" << endl;
                is_host = false;
            }
        }
        else
        {
            p.type = CMD_JOIN_ROOM;
            cout << ">>> İZLEYİCİ: Odaya katılınıyor... <<<" << endl;
        }
        send_packet(p);

        if (is_host)
            cout << ">>> YAYINCI MODU AKTİF <<<" << endl;
        else
            cout << ">>> İZLEYİCİ MODU AKTİF <<<" << endl;

        while (is_running)
        {
            if (is_host)
            {
                vector<uchar> frame_data;
                if (streamer.get_next_frame(frame_data))
                {
                    Packet p;
                    p.type = CMD_VIDEO_DATA;
                    p.room_id = 0;
                    p.payload_size = frame_data.size();
                    send_packet(p);
                    send(socket_fd, frame_data.data(), frame_data.size(), MSG_NOSIGNAL);

                    // Kendisi de ne gönderdiğini görmesi için yerel olarak çöz ve göster
                    Mat local_decode = imdecode(frame_data, IMREAD_COLOR);
                    imshow("Teleparty - Yayın", local_decode);

                    this_thread::sleep_for(chrono::milliseconds(40));
                }
                else
                {
                    streamer.restart(); // Video bitince başa sar
                }
            }

            // İzleyici ise
            else
            {
                Mat display_frame;
                bool show = false;

                // Kilitli bölgeye hızlıca girip veriyi kopyala
                // Burada neden ekstra parantez kullanıyoruz iyi öğren
                {
                    lock_guard<mutex> lock(frame_mutex);
                    if (new_frame_available)
                    {
                        display_frame = last_received_frame.clone(); // Kopyala
                        new_frame_available = false;
                        show = true;
                    }
                }

                // Çizim işlemini kilit dışında yap (Thread Safe)
                if (show && !display_frame.empty())
                {
                    imshow("Teleparty - İzleyici", display_frame);
                }
            }

            // Ortak İşlem
            int key = waitKey(10);
            if (key == 'q')
            {
                is_running = false;
                break;
            }
        }

        if (receiver_thread.joinable())
            receiver_thread.join();
        close(socket_fd);
    }
};

int main()
{
    Client client;
    if (client.connect_to_server("127.0.0.1", 8080))
    {
        client.run();
    }
    return 0;
}