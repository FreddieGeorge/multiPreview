#include "my_v4l2.h"
#include "my_buffer.h"

float test[IMAGEHEIGHT][IMAGEWIDTH][3];

my_v4l2::my_v4l2(int chn, char *filename)
{
    isInit = 0;

    m_chn = chn;

    struct v4l2_input inp;
    struct v4l2_streamparm parms;
    struct v4l2_format format;

    v4l2_fd = open(filename, O_RDWR | O_NONBLOCK, 0);
    if (v4l2_fd < 0)
    {
        printf("open %s error\r\n", filename);
        return;
    }
    else
        printf("open %s in fd %d \r\n", filename, v4l2_fd);

    memset(&inp, 0, sizeof(inp));
    inp.index = 0;
    if (-1 == ioctl(v4l2_fd, VIDIOC_S_INPUT, &inp))
    {
        printf("VIDIOC_S_INPUT %d error!\n", inp.index);
        return;
    }

    // set parm
    memset(&parms, 0, sizeof(parms));
    parms.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    parms.parm.capture.timeperframe.numerator = 1;
    parms.parm.capture.timeperframe.denominator = 60; // FPS
    // parms.parm.capture.timeperframe.denominator = 50; // FPS
    parms.parm.capture.capturemode = V4L2_MODE_VIDEO;
    parms.parm.capture.reserved[0] = 0;
    parms.parm.capture.reserved[1] = 0; /*2:command, 1: wdr, 0: normal*/
    if (-1 == ioctl(v4l2_fd, VIDIOC_S_PARM, &parms))
    {
        printf("VIDIOC_S_PARM error\n");
    }

    // get foramt
    CLEAR(format);
    format.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    if (ioctl(v4l2_fd, VIDIOC_G_FMT, &format) == -1)
    {
        printf("VIDIOC_G_FMT error !\n");
    }
    printf("V4L2: getting format: %c%c%c%c %ux%u\n", pixfmtstr(format.fmt.pix_mp.pixelformat), format.fmt.pix_mp.width, format.fmt.pix_mp.height);

    // set format
    CLEAR(format);
    format.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    format.fmt.pix_mp.width = IMAGEWIDTH;
    format.fmt.pix_mp.height = IMAGEHEIGHT;
    format.fmt.pix_mp.pixelformat = V4L2_PIX_FMT_NV21;
    format.fmt.pix_mp.field = V4L2_FIELD_NONE;
    format.fmt.pix_mp.colorspace = V4L2_COLORSPACE_REC709;
    if (ioctl(v4l2_fd, VIDIOC_S_FMT, &format) == -1)
    {
        printf("VIDIOC_S_FMT error !\n");
        return;
    }
    else
        printf("VIDIOC_S_FMT success\n");

    // get foramt
    CLEAR(format);
    format.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    if (ioctl(v4l2_fd, VIDIOC_G_FMT, &format) == -1)
    {
        printf("VIDIOC_G_FMT error !\n");
    }
    printf("V4L2: getting format: %c%c%c%c %ux%u\n", pixfmtstr(format.fmt.pix_mp.pixelformat), format.fmt.pix_mp.width, format.fmt.pix_mp.height);

    isInit = 1;

    for (int i = 0; i < T507_PREVIEW_BUF_NUM; i++)
    {
        bUse[i] = false;
		m_addr[i] = NULL;
		m_buf[i] = (struct v4l2_buffer *)malloc(sizeof(struct v4l2_buffer));
        memset(m_buf[i], 0, sizeof(struct v4l2_buffer));
		m_buf[i]->m.planes = (struct v4l2_plane *)malloc(sizeof(struct v4l2_plane));
		memset(m_buf[i]->m.planes, 0, sizeof(struct v4l2_plane));
    }
    usingIndex = 0;

    printf("isInit = %d\n", isInit);
}

my_v4l2::~my_v4l2()
{
    unsigned int i;

    StreamOFF();

    // 关闭设备
    close(v4l2_fd);
}

int my_v4l2::create()
{
	ion_mem mem;

    struct v4l2_buffer* buf;
    struct v4l2_requestbuffers req;

    CLEAR(req);
    req.count = T507_PREVIEW_BUF_NUM;
    req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    req.memory = V4L2_MEMORY_USERPTR;

    if (ioctl(v4l2_fd, VIDIOC_REQBUFS, &req) < 0)
    {
        printf("request for buffers error\n");
        return FAILURE;
    }

    for (unsigned int i = 0; i < req.count; i++)
    {
        buf = m_buf[i];
        memset(buf->m.planes, 0, sizeof(struct v4l2_plane));
        buf->type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
		buf->memory = V4L2_MEMORY_USERPTR;
		buf->index = i;
		buf->length = 1;
        if (buf->m.planes == NULL)
        {
            printf("buf.m.planes calloc failed!\n");
            return FAILURE;
        }
        // 查询
        if (ioctl(v4l2_fd, VIDIOC_QUERYBUF, buf) == -1)
        {
            printf("query buffer error\n");
            return FAILURE;
        }

		my_buffer::getInstance()->getVideobuffer(m_chn,i,&mem);
		buf->m.planes[0].m.userptr = mem.virt;

		m_buffers[i] = (void*)buf->m.planes[0].m.userptr;



        quitBuffer(i);
    }

    printf("chn%d create vi success!\n", m_chn);

    return SUCCESS;
}

int my_v4l2::getFd()
{
    if (!isInit)
    {
        printf("VI not created!\n");
        return -1;
    }

    return v4l2_fd;
}

int my_v4l2::StreamON()
{
    enum v4l2_buf_type type;

    type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;

    if (ioctl(v4l2_fd, VIDIOC_STREAMON, &type) == -1)
    {
        printf("VIDIOC_STREAMON error\r\n");
        return FAILURE;
    }

    printf("chn%d Stream ON!!\n",m_chn);
    return SUCCESS;
}

int my_v4l2::StreamOFF()
{
    enum v4l2_buf_type type;

    type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    if (ioctl(v4l2_fd, VIDIOC_STREAMOFF, &type) == -1)
    {
        printf("VIDIOC_STREAMOFF error\r\n");
        return FAILURE;
    }
    return SUCCESS;
}

void* my_v4l2::getFrame()
{
    int i = 0;
    int ret;
    fd_set fds;
    struct timeval tv;

    FD_ZERO(&fds);
    FD_SET(v4l2_fd, &fds);

    /* Timeout. */
    tv.tv_sec = 2;
    tv.tv_usec = 0;

    ret = select(v4l2_fd + 1, &fds, NULL, NULL, &tv);

    if (0 == ret)
    {
        fprintf(stderr, "select timeout\n");
        // exit(EXIT_FAILURE);
        return NULL;
    }

	for(i=0; i<T507_PREVIEW_BUF_NUM; i++)
	{
		if(!bUse[i])  // 当前缓存块未被使用
			break;
	}

	if(i == T507_PREVIEW_BUF_NUM)
	{
		printf("VI(%d) exceed max frame num(%d)!\n", m_chn, T507_PREVIEW_BUF_NUM);
		return NULL;
	}
    // 出队
    if (ioctl(v4l2_fd, VIDIOC_DQBUF, m_buf[i]) < 0)
    {
        printf("VIDIOC_DQBUF error!\r\n");
        return NULL;
    }

    m_addr[i] = m_buffers[i];
    bUse[i] = true;
    usingIndex = i;

    // printf("dquit buffer id = %d \n",usingIndex);

    return m_addr[i];
}

void* my_v4l2::getFrame(int idx)
{
    int i = 0;
    int ret;
    fd_set fds;
    struct timeval tv;

    FD_ZERO(&fds);
    FD_SET(v4l2_fd, &fds);

    /* Timeout. */
    tv.tv_sec = 2;
    tv.tv_usec = 0;

    ret = select(v4l2_fd + 1, &fds, NULL, NULL, &tv);

    if (0 == ret)
    {
        fprintf(stderr, "select timeout\n");
        // exit(EXIT_FAILURE);
        return NULL;
    }

    // 出队
    if (ioctl(v4l2_fd, VIDIOC_DQBUF, m_buf[idx]) < 0)
    {
        printf("VIDIOC_DQBUF error!\r\n");
        return NULL;
    }

    m_addr[idx] = m_buffers[idx];
    bUse[idx] = true;
    usingIndex = idx;

    // printf("dquit buffer id = %d \n",usingIndex);

    return m_addr[idx];
}

int my_v4l2::quitBuffer(int idx)
{

    if (ioctl(v4l2_fd, VIDIOC_QBUF, m_buf[idx]) < 0)
    {
        printf("VIDIOC_QBUF error \r\n");
        return FAILURE;
    }

    // printf("quitBuffer id = %d\n", idx);


    return SUCCESS;
}

int my_v4l2::quitBuffer()
{
    for (int i = T507_PREVIEW_BUF_NUM -1 ; i >= 0; i--)
    {
        if (bUse[i])
        {
            if (ioctl(v4l2_fd, VIDIOC_QBUF, m_buf[i]) < 0)
            {
                printf("VIDIOC_QBUF error \r\n");
                return FAILURE;
            }
            // printf("quitBuffer id = %d\n", i);
            bUse[i] = false;
        }
    }

    return SUCCESS;
}


void *my_v4l2::getBuffer(unsigned int index)
{
	return m_buffers[index];
}


void my_v4l2::setBuffer(unsigned int index, void* virAddr)
{
	m_buffers[index] = virAddr;
}


int my_v4l2::getInitStatus()
{
    return isInit;
}

int my_v4l2::setMirror(bool bMirror)
{
    struct v4l2_control control;

    printf("setMirrorAndFlip. mirror=%d\n", bMirror);

    if (!isInit)
    {
        printf("VI not created!\n");
        return -1;
    }

    // 由于HD250竖屏显示，mirror与flip相反
    control.id = V4L2_CID_VFLIP;
    control.value = bMirror;
    if (-1 == ioctl(v4l2_fd, VIDIOC_S_CTRL, &control))
    {
        printf("VIDIOC_S_CTRL failed\n");
        return -1;
    }
    return 0;
}

int my_v4l2::setFlip(bool bFlip)
{
    struct v4l2_control control;

    printf("setMirrorAndFlip.flip=%d\n", bFlip);

    if (!isInit)
    {
        printf("VI not created!\n");
        return -1;
    }

    // 由于HD250竖屏显示，mirror与flip相反
    control.id = V4L2_CID_HFLIP;
    control.value = bFlip;
    if (-1 == ioctl(v4l2_fd, VIDIOC_S_CTRL, &control))
    {
        printf("VIDIOC_S_CTRL failed\n");
        return -1;
    }
    return 0;
}

int my_v4l2::setMirrorAndFlip(bool bMirror, bool bFlip)
{
    struct v4l2_control control;

    printf("setMirrorAndFlip. mirror=%d, flip=%d\n", bMirror, bFlip);

    if (isInit != 1)
    {
        printf("VI not created!\n");
        return -1;
    }

    // 由于HD250竖屏显示，mirror与flip相反
    control.id = V4L2_CID_HFLIP;
    control.value = bFlip;
    if (-1 == ioctl(v4l2_fd, VIDIOC_S_CTRL, &control))
    {
        printf("VIDIOC_S_CTRL failed\n");
        return -1;
    }

    control.id = V4L2_CID_VFLIP;
    control.value = bMirror;
    if (-1 == ioctl(v4l2_fd, VIDIOC_S_CTRL, &control))
    {
        printf("VIDIOC_S_CTRL failed\n");
        return -1;
    }
    return 0;
}