#ifndef VIDEOSTREAMER_HPP
#define VIDEOSTREAMER_HPP

#include <opencv2/opencv.hpp>
#include <vector>
#include <iostream>

using namespace std;
using namespace cv;

class VideoStreamer {
private:
    VideoCapture cap;
    Mat current_frame;

public:
    VideoStreamer() {}

    // Videoyu Yükleme
    bool load_video(string filepath) {
        cap.open(filepath);
        if (!cap.isOpened()) {
            cerr << "HATA: Video dosyasi acilamadi: " << filepath << endl;
            return false;
        }
        return true;
    }

    // 1. ENCODE: Kareyi yakala ve sıkıştır (JPEG)
    bool get_next_frame(vector<uchar>& buffer) {
        if (!cap.read(current_frame)) return false; 
        if (current_frame.empty()) return false;

        resize(current_frame, current_frame, Size(640, 360));
        imencode(".jpg", current_frame, buffer);
        return true;
    }

    // 2. DECODE: Sadece veriyi Matris'e çevir (Ekrana basma!)
    // Bu fonksiyon artık void değil, Mat döndürüyor.
    Mat decode_frame(const vector<uchar>& data) {
        if (data.empty()) return Mat();
        try {
            return imdecode(data, IMREAD_COLOR);
        } catch (cv::Exception& e) {
            cerr << "Decode Hatasi: " << e.what() << endl;
            return Mat();
        }
    }

    void restart() {
        cap.set(CAP_PROP_POS_FRAMES, 0);
    }
};
#endif