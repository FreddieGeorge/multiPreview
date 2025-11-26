#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <asm/types.h>
#include <string.h>
#include <signal.h>

// #include "my_fb.h"
#include "my_v4l2.h"
#include "my_opengl.h"
#include "common.h"

bool bThreadShouldStop = false;

my_v4l2 *g_v4l2[DISP_CHN_NUM] = {nullptr};

void save_yuv(const void *yuv_vAddr, char *file_path, int w, int h)
{
    FILE *fp;

    fp = fopen(file_path, "w+");
    if (fp == NULL)
    {
        printf("%s: Error: cannot open file !\n", __func__);
        return;
    }
    int ret = fwrite(yuv_vAddr, 1, w * h * 3 / 2, fp);
    if (ret <= 0)
    {
        printf("%s: Error: cannot write file !\n", __func__);
        return;
    }

    printf(" === save_yuv ====\n");

    fclose(fp);

    return;
}



static void *runOpenGL(void *arg)
{

    int fd = -1;
    CT507Graphics::getInstance()->initOpenGL();

    cpu_set_t mask;
    CPU_ZERO(&mask);
    CPU_SET(3, &mask);
    pthread_setaffinity_np(pthread_self(), sizeof(mask), &mask);

    while (!bThreadShouldStop)
    {
        CT507Graphics::getInstance()->picDraw();
    }
}

bool startOpengl()
{
    pthread_t ret = 0;
    pthread_attr_t attr;

    // 单独设置一个线程用于创建和刷新openGL
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    pthread_create(&ret, &attr, runOpenGL, nullptr);
    return true;
}

static int vi_chn = 0;

static void *listen_body(void *arg)
{

    int chn_num = vi_chn; // 当前的线程所表示的vi通道

    int ret, fd, maxFd = 0;

    struct timeval tv;
    fd_set read_fds;

    if (chn_num < DISP_CHN_NUM)
    {
        cpu_set_t mask;
        CPU_ZERO(&mask);
        CPU_SET(1 + chn_num, &mask);
        pthread_setaffinity_np(pthread_self(), sizeof(mask), &mask);
    }

    while (!bThreadShouldStop)
    {
        // for (int i = 0; i < T507_PREVIEW_BUF_NUM; i++)
        // {
            CT507Graphics::getInstance()->load_texture(g_v4l2[chn_num]->getFrame(), IMAGEWIDTH, IMAGEHEIGHT, chn_num);
        // }
        g_v4l2[chn_num]->quitBuffer();
    }
}

bool startChn()
{
    pthread_t ret = 0;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);

    /* 开启视频预览和编码 */
    for (int i = 0; i < DISP_CHN_NUM; i++)
    {
        printf("ready to start chn: i = %d\n", i);
        vi_chn = i;
        pthread_create(&ret, &attr, listen_body, nullptr);
    }
    pthread_attr_destroy(&attr);
    return true;
}

static void exit_handle(int signalnum)
{
    for (int i = 0; i < DISP_CHN_NUM; i++)
    {
        if(g_v4l2[i] != nullptr)
        {
            g_v4l2[i]->StreamOFF();
            delete g_v4l2[i];
        }
    }

    bThreadShouldStop = true;
}

static void recvSignal(int sig)  
{  

}  

// usage : v4l2_to_screen ([0-CAM_MAX])
int main(int argc, char *argv[])
{
    signal(SIGINT, exit_handle);
	signal(SIGKILL, exit_handle);
	signal(SIGSEGV, recvSignal);

    // alloc buffer
    for (int i = 0; i < DISP_CHN_NUM; i++)
    {
        my_buffer::getInstance()->AllocVideoBuffer(i, 1920 * 1088 * 3 / 2);
    }

    // init openGL
    CT507Graphics::getInstance();

    char *buf = "/dev/video";
    for (int i = 0; i < DISP_CHN_NUM; i++)
    {
        char *video_filename = new char[strlen(buf) + sizeof(i) + 4];

        sprintf(video_filename, "%s%d", buf, i);

        printf("*** ready to open %s ***\n", video_filename);
        g_v4l2[i] = new my_v4l2(i, video_filename);
        g_v4l2[i]->create();

        g_v4l2[i]->StreamON();

        delete[] video_filename;
    }

    // create thread to run OpenGL
    startOpengl();

    // create thread to Q buffer
    startChn();

    while (!bThreadShouldStop)
    {
        usleep(1000 * 1000);
    }
    // }
    return 1;
}