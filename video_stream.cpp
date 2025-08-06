
#include <iostream>
#include <vector>
#include <string>
#include <optional>
#include <getopt.h>
#include <gst/gst.h>
#include <gst/app/app.h>
#include <iio.h>
#include <fstream>
#include <chrono>
#include <mutex>
#include <thread>
#include <ctime>
#include "image_data.h"

using namespace std;

#define DEFAULT_LOCATION "rtsp://127.0.0.1:8554/test"

static GstElement *pipeline = NULL;

// IMU相关全局变量
static struct iio_context *imu_ctx = nullptr;
static struct iio_device *gyro_dev = nullptr;
static struct iio_device *accel_dev = nullptr;
static std::ofstream gcsv_file;
static std::string video_filename;
static uint64_t start_timestamp_ms = 0;
static std::mutex imu_mutex;
static bool imu_running = false;
static std::thread imu_thread;

static void usage(void)
{
    printf(
        "Usage: [OPTION]\n"
        "-h, --help              help\n"
        "-r, --rcmode            rc mode\n"
        "-i, --iframes           iframes\n"
        "-o, --output            output video filename (without extension)\n"
        "-b, --bps               bps\n");
}

// 初始化IMU设备
static bool init_imu()
{
    imu_ctx = iio_create_default_context();
    if (!imu_ctx)
    {
        printf("Failed to create IIO context\n");
        return false;
    }

    // 查找BMI088陀螺仪设备
    gyro_dev = iio_context_find_device(imu_ctx, "bmi088_gyro");
    if (!gyro_dev)
    {
        printf("Failed to find bmi088_gyro device\n");
        iio_context_destroy(imu_ctx);
        return false;
    }

    // 查找BMI088加速度计设备
    accel_dev = iio_context_find_device(imu_ctx, "bmi088-accel");
    if (!accel_dev)
    {
        printf("Failed to find bmi088-accel device\n");
        iio_context_destroy(imu_ctx);
        return false;
    }

    printf("IMU devices initialized successfully with polling mode\n");
    return true;
}

// 读取IMU数据
static struct imu_data read_imu_data()
{
    struct imu_data data = {0};
    data.timestamp_ms = _tick_get();

    // 轮询模式：直接读取属性值
    if (gyro_dev)
    {
        struct iio_channel *gx_ch = iio_device_find_channel(gyro_dev, "anglvel_x", false);
        struct iio_channel *gy_ch = iio_device_find_channel(gyro_dev, "anglvel_y", false);
        struct iio_channel *gz_ch = iio_device_find_channel(gyro_dev, "anglvel_z", false);

        if (gx_ch && gy_ch && gz_ch)
        {
            long long gx_val, gy_val, gz_val;
            if (iio_channel_attr_read_longlong(gx_ch, "raw", &gx_val) == 0)
                data.gx = (int16_t)gx_val;
            if (iio_channel_attr_read_longlong(gy_ch, "raw", &gy_val) == 0)
                data.gy = (int16_t)gy_val;
            if (iio_channel_attr_read_longlong(gz_ch, "raw", &gz_val) == 0)
                data.gz = (int16_t)gz_val;
        }
    }

    if (accel_dev)
    {
        struct iio_channel *ax_ch = iio_device_find_channel(accel_dev, "accel_x", false);
        struct iio_channel *ay_ch = iio_device_find_channel(accel_dev, "accel_y", false);
        struct iio_channel *az_ch = iio_device_find_channel(accel_dev, "accel_z", false);

        if (ax_ch && ay_ch && az_ch)
        {
            long long ax_val, ay_val, az_val;
            if (iio_channel_attr_read_longlong(ax_ch, "raw", &ax_val) == 0)
                data.ax = (int16_t)ax_val;
            if (iio_channel_attr_read_longlong(ay_ch, "raw", &ay_val) == 0)
                data.ay = (int16_t)ay_val;
            if (iio_channel_attr_read_longlong(az_ch, "raw", &az_val) == 0)
                data.az = (int16_t)az_val;
        }
    }

    return data;
}

// 初始化GCSV文件
static bool init_gcsv_file(const std::string &filename)
{
    std::string gcsv_filename = filename + ".gcsv";
    gcsv_file.open(gcsv_filename, std::ios::out);
    if (!gcsv_file.is_open())
    {
        printf("Failed to create GCSV file: %s\n", gcsv_filename.c_str());
        return false;
    }

    start_timestamp_ms = _tick_get();

    // 写入GCSV文件头
    gcsv_file << "GYROFLOW IMU LOG\n";
    gcsv_file << "version,1.3\n";
    gcsv_file << "id,_video_stream\n";
    gcsv_file << "orientation,YxZ\n";
    gcsv_file << "note,BMI088_IMU_data\n";
    gcsv_file << "fwversion,1.0.0\n";
    gcsv_file << "timestamp," << (start_timestamp_ms / 1000) << "\n";
    gcsv_file << "vendor,\n";
    gcsv_file << "videofilename," << filename + ".mp4" << "\n";
    gcsv_file << "tscale,0.001\n";
    gcsv_file << "gscale,0.00122173047\n";
    gcsv_file << "ascale,0.00048828125\n";
    gcsv_file << "t,gx,gy,gz,ax,ay,az\n";
    gcsv_file.flush();

    printf("GCSV file initialized: %s\n", gcsv_filename.c_str());
    return true;
}

// 写入IMU数据到GCSV文件
static void write_imu_to_gcsv(const struct imu_data &data)
{
    if (!gcsv_file.is_open())
        return;

    std::lock_guard<std::mutex> lock(imu_mutex);
    uint64_t relative_time = data.timestamp_ms - start_timestamp_ms;
    gcsv_file << relative_time << ","
              << data.gx << "," << data.gy << "," << data.gz << ","
              << data.ax << "," << data.ay << "," << data.az << "\n";
    gcsv_file.flush();
}

// 清理IMU资源
static void cleanup_imu()
{
    imu_running = false;

    // 等待IMU线程结束
    if (imu_thread.joinable())
    {
        imu_thread.join();
    }

    if (gcsv_file.is_open())
    {
        gcsv_file.close();
        printf("GCSV file closed\n");
    }

    if (imu_ctx)
    {
        iio_context_destroy(imu_ctx);
        imu_ctx = nullptr;
        printf("IMU context destroyed\n");
    }
}

static void _close(int sig)
{
    (void)sig;
    printf("\nCtrl+c - Shutting down gracefully...\n");

    // 停止IMU数据采集
    cleanup_imu();

    // 发送EOS事件让GStreamer正确关闭文件
    if (pipeline)
    {
        printf("Sending EOS event to pipeline...\n");
        gst_element_send_event(pipeline, gst_event_new_eos());
    }
}

// IMU数据采集线程函数
static void imu_thread_func()
{
    printf("IMU thread started in polling mode\n");

    while (imu_running)
    {
        // 轮询模式：读取IMU数据并写入文件
        struct imu_data data = read_imu_data();
        write_imu_to_gcsv(data);

        // 轮询模式：5ms间隔，对应200Hz采样率
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }

    printf("IMU thread stopped\n");
}

int main(int argc, char *argv[])
{
    signal(SIGINT, _close);
    gst_init(&argc, &argv);
    // Define the options
    const char *optString = "hr:b:i:o:";
    struct option longOptions[] = {
        {"help", no_argument, nullptr, 'h'},
        {"rcmode", required_argument, nullptr, 'r'},
        {"bps", required_argument, nullptr, 'b'},
        {"iframes", required_argument, nullptr, 'i'},
        {"output", required_argument, nullptr, 'o'},
        {nullptr, 0, nullptr, 0}};

    // Parse the command line arguments
    int rcmode = 1; // constant value
    int bps = 10000000;
    int iframes = 5;
    int opt;
    int option_index = 0;
    string *output_filename = nullptr;
    while ((opt = getopt_long(argc, argv, optString, longOptions, &option_index)) != -1)
    {
        switch (opt)
        {
        case 'h':
            usage();
            return 0;
            break;
        case 'b':
            bps = atoi(optarg);
            if (bps <= 0)
            {
                cerr << "Invalid bps value: " << optarg << endl;
                return 1;
            }
            g_print("bps: %d\n", bps);
            break;
        case 'r':
            rcmode = atoi(optarg);
            if (rcmode < 0 || rcmode > 1)
            {
                cerr << "Invalid rc mode value: " << optarg << endl;
                return 1;
            }
            g_print("rc mode: %d\n", rcmode);
            break;
        case 'i':
            iframes = atoi(optarg);
            if (iframes <= 0)
            {
                cerr << "Invalid iframe value: " << optarg << endl;
                return 1;
            }
            g_print("iframes: %d\n", iframes);
            break;
        case 'o':
            output_filename = new string(optarg);
            break;
        default:
            cerr << "Unknown option: " << opt << endl;
            return 1;
        }
    }
    // Check for remaining arguments
    if (optind < argc)
    {
        cout << "Remaining arguments: ";
        for (int i = optind; i < argc; ++i)
        {
            cout << argv[i] << " ";
        }
        cout << endl;
    }

    if (output_filename == nullptr)
    {
        // 生成默认文件名：video_YYYYMMDD_HHMMSS
        auto now = std::chrono::system_clock::now();
        auto time_t = std::chrono::system_clock::to_time_t(now);
        auto tm = *std::localtime(&time_t);
        char buffer[64];
        std::strftime(buffer, sizeof(buffer), "video_%Y%m%d_%H%M%S", &tm);
        output_filename = new string(buffer);
    }

    video_filename = *output_filename;
    printf("Video will be saved as: %s.mp4\n", video_filename.c_str());
    printf("IMU data will be saved as: %s.gcsv\n", video_filename.c_str());

    // 初始化IMU
    if (!init_imu())
    {
        printf("Warning: Failed to initialize IMU, continuing without IMU data\n");
    }
    else
    {
        if (!init_gcsv_file(video_filename))
        {
            printf("Warning: Failed to initialize GCSV file\n");
        }
        else
        {
            imu_running = true;
        }
    }

    GstElement *src, *capsfilter1;
    GstElement *encoder1, *h264parse, *mp4mux, *filesink;
    GstCaps *caps1;
    GstBus *bus;
    GstMessage *msg;

    pipeline = gst_pipeline_new("video-pipeline");
    src = gst_element_factory_make("v4l2src", "src");
    capsfilter1 = gst_element_factory_make("capsfilter", "capsfilter1");

    encoder1 = gst_element_factory_make("mpph264enc", "encoder1");
    h264parse = gst_element_factory_make("h264parse", "h264parse");

    mp4mux = gst_element_factory_make("mp4mux", "mp4mux");
    filesink = gst_element_factory_make("filesink", "filesink");

    g_object_set(src, "device", "/dev/video11", "io-mode", 4, "do-timestamp", TRUE, NULL);

    string caps1_str = "video/x-raw(memory:DMABuf), width=" + to_string(WIDTH) + ", height=" + to_string(HEIGHT) + ", framerate=60/1";
    caps1 = gst_caps_from_string(caps1_str.c_str());
    g_object_set(capsfilter1, "caps", caps1, NULL);
    gst_caps_unref(caps1);

    if (rcmode != 0)
    {
        g_object_set(encoder1, "gop", iframes, "rc-mode", rcmode, "bps", bps, NULL);
    }
    else
    {
        g_object_set(encoder1, "gop", iframes, "rc-mode", rcmode, NULL);
    }

    string mp4_filename = video_filename + ".mp4";
    g_object_set(filesink, "location", mp4_filename.c_str(), NULL);

    gst_bin_add_many(GST_BIN(pipeline), src, capsfilter1,
                     encoder1, h264parse,
                     mp4mux, filesink, NULL);

    // src-->capsfilter1-->encoder1-->h264parse-->mp4mux-->filesink
    if (!gst_element_link_many(src, capsfilter1, encoder1, h264parse, mp4mux, filesink, NULL))
    {
        g_printerr("Failed to link src, capsfilter1, encoder1, h264parse, mp4mux, filesink\n");
        return 1;
    }

    gst_element_set_state(pipeline, GST_STATE_PLAYING);
    g_print("Pipeline is set to PLAYING.\n");

    // 启动IMU数据采集线程
    imu_thread = std::thread(imu_thread_func);
    printf("IMU data collection thread started\n");

    bus = gst_element_get_bus(pipeline);
    msg = gst_bus_timed_pop_filtered(bus, GST_CLOCK_TIME_NONE,
                                     static_cast<GstMessageType>(GST_MESSAGE_ERROR | GST_MESSAGE_EOS));

    if (msg != NULL)
    {
        GError *err;
        gchar *debug_info;
        switch (GST_MESSAGE_TYPE(msg))
        {
        case GST_MESSAGE_ERROR:
            gst_message_parse_error(msg, &err, &debug_info);
            g_printerr("Error received from element %s: %s\n",
                       GST_OBJECT_NAME(msg->src), err->message);
            g_printerr("Debugging information: %s\n",
                       debug_info ? debug_info : "none");
            g_clear_error(&err);
            g_free(debug_info);
            break;
        case GST_MESSAGE_EOS:
            g_print("End-Of-Stream reached.\n");
            break;
        default:
            g_printerr("Unexpected message received.\n");
            break;
        }
        gst_message_unref(msg);
    }

    gst_object_unref(bus);

    gst_element_set_state(pipeline, GST_STATE_NULL);
    gst_object_unref(pipeline);

    // 清理资源
    cleanup_imu();

    printf("Application terminated successfully\n");
    return 0;
}
