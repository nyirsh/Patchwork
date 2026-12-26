// The screen, pads and system events, as vitals' app has them (vitals/ps3/vitals-app/src/platform_ps3.c,
// which sets the RSX up as PS3DK's hello-ppu-font-render does): two display buffers in RSX memory in the
// console's own video mode, flipped on vertical blank, and a canvas in main memory mapped for the RSX,
// which its 2D engine scales into the display buffer with bilinear filtering.
//
// What's changed from vitals: the canvas has the TV's shape, 960x720 on a 4:3 TV (vitals draws 16:9
// everywhere, squeezed on a 4:3 TV), and the CPU's fallback scales any canvas size; the pads give the
// app's keys, SELECT and the left stick across too.
#include "platform.h"

#include "app.h"

#include <cell/cell_fs.h>
#include <cell/pad.h>
#include <cell/sysutil.h>
#include <cell/sysutil_sysparam.h>
#include <malloc.h>
#include <ppu-types.h>
#include <rsx/gcm_sys.h>
#include <rsx/rsx.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/memory.h>
#include <sys/sys_time.h>
#include <sys/timer.h>
#include <sysutil/video.h>
#include <unistd.h>

#define LOG(...) printf("patchwork-app: " __VA_ARGS__), printf("\n")

#define CB_SIZE 0x100000
#define HOST_SIZE (32 * 1024 * 1024)
#define GCM_LABEL_INDEX 255
#define FLIP_TIMEOUT_US 2000000

static gcmContextData *context;
static uint32_t *buffers[2];
static uint16_t screen_width, screen_height;
static int shown, current;
// The canvas the app draws in, in the main memory mapped for the RSX (after its command buffer), so the
// RSX's 2D engine scales it into a display buffer itself. Else (rsx_scaling 0) in plain memory, and
// the CPU scales it into frame, which each flip copies into the back buffer
static uint32_t *mapped_canvas, *plain_canvas, *frame;
static u32 canvas_offset, buffer_offsets[2];
static int rsx_scaling;
// The screen's own size when it's 16:9 with square pixels (1920x1080, 1280x720), so the app draws at
// the screen's resolution and the RSX copies it as it is; else 1280x720, or 960x720 on a 4:3 TV, the
// RSX scaling it (the SD modes, and 1080's narrower ones: 1600, 1440, 1280 and 960 across)
static int canvas_width = 1280, canvas_height = 720;
static volatile int exit_requested;
// The system draws over the app (the PS button's menu, a dialog, the keyboard): it needs a frame
// flipped every vertical blank meanwhile, and the app only draws when its screen changes
static volatile int system_menu, system_drawing;
static void (*listener)(uint64_t status, uint64_t parameter);

// 0 when the RSX got there within 2 seconds
static int wait_rsx_idle(void)
{
    u32 label = 1;
    rsxSetWriteBackendLabel(context, GCM_LABEL_INDEX, label);
    rsxSetWaitLabel(context, GCM_LABEL_INDEX, label);
    label++;
    rsxSetWriteBackendLabel(context, GCM_LABEL_INDEX, label);
    rsxFlushBuffer(context);
    for (int waited = 0; *(vu32 *)gcmGetLabelAddress(GCM_LABEL_INDEX) != label; waited += 30)
    {
        if (waited >= 2000000)
            return -1;
        usleep(30);
    }
    return 0;
}

static int wait_flip(void)
{
    int waited = 0;
    while (gcmGetFlipStatus() != 0)
    {
        if (waited >= FLIP_TIMEOUT_US)
            return 0;
        usleep(200);
        waited += 200;
    }
    gcmResetFlipStatus();
    return 1;
}

static void on_system_event(uint64_t status, uint64_t parameter, void *user)
{
    (void)user;
    if (status == CELL_SYSUTIL_REQUEST_EXITGAME)
        exit_requested = 1;
    else if (status == CELL_SYSUTIL_SYSTEM_MENU_OPEN)
        system_menu = 1;
    else if (status == CELL_SYSUTIL_SYSTEM_MENU_CLOSE)
        system_menu = 0;
    else if (status == CELL_SYSUTIL_DRAWING_BEGIN)
        system_drawing = 1;
    else if (status == CELL_SYSUTIL_DRAWING_END)
        system_drawing = 0;
    if (listener)
        listener(status, parameter);
}

void platform_on_event(void (*function)(uint64_t status, uint64_t parameter))
{
    listener = function;
}

int platform_display_init(void)
{
    sys_addr_t host = 0;
    int rc = sys_memory_allocate(HOST_SIZE, SYS_MEMORY_PAGE_SIZE_1M, &host);
    if (rc != 0)
    {
        LOG("display: sys_memory_allocate 0x%08X", (unsigned)rc);
        return -1;
    }
    rsxInit(&context, CB_SIZE, HOST_SIZE, (void *)(uintptr_t)host);
    if (context == NULL)
    {
        LOG("display: rsxInit failed");
        return -2;
    }
    videoState state;
    videoResolution resolution;
    rc = videoGetState(VIDEO_PRIMARY, 0, &state);
    if (rc != 0 || state.state != 0)
    {
        LOG("display: videoGetState 0x%08X, state %d", (unsigned)rc, state.state);
        return -3;
    }
    // The console's own mode, as the XMB has it: switching the TV to another (vitals tried 720p) took it
    // 2 seconds and left a black screen, so the canvas is scaled instead
    uint8_t chosen = state.displayMode.resolution;
    rc = videoGetResolution(chosen, &resolution);
    if (rc != 0)
    {
        LOG("display: videoGetResolution(%d) 0x%08X", chosen, (unsigned)rc);
        return -4;
    }
    videoConfiguration configuration;
    memset(&configuration, 0, sizeof(configuration));
    configuration.resolution = chosen;
    configuration.format = VIDEO_BUFFER_FORMAT_XRGB;
    configuration.pitch = resolution.width * sizeof(u32);
    configuration.aspect = state.displayMode.aspect;
    if (wait_rsx_idle() != 0)
        LOG("display: the RSX didn't go idle within 2 seconds");
    rc = videoConfigure(VIDEO_PRIMARY, &configuration, NULL, 0);
    if (rc != 0)
    {
        LOG("display: videoConfigure 0x%08X", (unsigned)rc);
        return -5;
    }
    gcmSetFlipMode(GCM_FLIP_VSYNC);
    gcmResetFlipStatus();
    screen_width = resolution.width;
    screen_height = resolution.height;
    for (int i = 0; i < 2; ++i)
    {
        u32 offset;
        int pitch = screen_width * (int)sizeof(u32);
        buffers[i] = rsxMemalign(64, (u32)pitch * screen_height);
        int mapped = buffers[i] != NULL ? rsxAddressToOffset(buffers[i], &offset) : -1;
        int set = mapped == 0 ? gcmSetDisplayBuffer(i, offset, pitch, screen_width, screen_height) : -1;
        if (mapped != 0 || set != 0)
        {
            LOG("display: buffer %d, rsxAddressToOffset 0x%08X, gcmSetDisplayBuffer 0x%08X", i, (unsigned)mapped,
                (unsigned)set);
            return -6;
        }
        buffer_offsets[i] = offset;
        memset(buffers[i], 0, (size_t)pitch * screen_height);
    }

    // The canvas's shape: the TV's. The HD modes are all 16:9; SD's follows the TV's setting
    int four_by_three = state.displayMode.aspect == VIDEO_ASPECT_4_3;
    if (!four_by_three && (int)screen_width * 9 == (int)screen_height * 16 && screen_height >= 720)
        canvas_width = screen_width, canvas_height = screen_height;
    else if (four_by_three)
        canvas_width = 960, canvas_height = 720;
    size_t canvas_bytes = (size_t)canvas_width * canvas_height * sizeof(uint32_t);

    // The canvas right after the command buffer, in the main memory rsxInit mapped for the RSX
    mapped_canvas = (uint32_t *)(uintptr_t)(host + CB_SIZE);
    rsx_scaling = rsxAddressToOffset(mapped_canvas, &canvas_offset) == 0 && canvas_bytes <= HOST_SIZE - CB_SIZE;
    if (rsx_scaling)
        memset(mapped_canvas, 0, canvas_bytes);
    else
    {
        LOG("display: the canvas can't be mapped for the RSX: scaled by the CPU");
        mapped_canvas = NULL;
        plain_canvas = memalign(128, canvas_bytes);
        frame = memalign(128, (size_t)screen_width * screen_height * sizeof(uint32_t));
        if (!plain_canvas || !frame)
        {
            LOG("display: no memory for the canvas and a %ux%u frame", screen_width, screen_height);
            return -7;
        }
        memset(plain_canvas, 0, canvas_bytes);
    }
    rc = cellSysutilRegisterCallback(0, on_system_event, NULL);
    if (rc != 0)
        LOG("display: cellSysutilRegisterCallback 0x%08X", (unsigned)rc);
    LOG("display: %ux%u (video mode %d, aspect %d), drawn at %dx%d", screen_width, screen_height, chosen,
        state.displayMode.aspect, canvas_width, canvas_height);
    return 0;
}

// Two pixels mixed, weight w (0 to 256) of the second: red and blue together, then green
static inline uint32_t mix(uint32_t a, uint32_t b, uint32_t w)
{
    uint32_t rb = (((a & 0xff00ffu) * (256 - w) + (b & 0xff00ffu) * w) >> 8) & 0xff00ffu;
    uint32_t g = (((a & 0x00ff00u) * (256 - w) + (b & 0x00ff00u) * w) >> 8) & 0x00ff00u;
    return rb | g;
}

// The canvas to the screen's size by the CPU, bilinear, a row at a time (vitals' scale(), for any
// canvas size): only when the RSX can't read the canvas
static void cpu_scale(const uint32_t *canvas, uint32_t *target)
{
    static uint16_t column[1920], row_of[1080];
    static uint8_t column_weight[1920], row_weight[1080];
    static uint32_t upper[1920], line[1920];
    unsigned width = screen_width < 1920 ? screen_width : 1920, height = screen_height < 1080 ? screen_height : 1080;
    const unsigned cw = (unsigned)canvas_width, ch = (unsigned)canvas_height;
    for (unsigned x = 0; x < width; ++x)
    {
        uint32_t f = (uint32_t)(((uint64_t)x * (cw - 1) << 8) / (width > 1 ? width - 1 : 1));
        column[x] = (uint16_t)(f >> 8);
        column_weight[x] = (uint8_t)(f & 255);
    }
    for (unsigned y = 0; y < height; ++y)
    {
        uint32_t f = (uint32_t)(((uint64_t)y * (ch - 1) << 8) / (height > 1 ? height - 1 : 1));
        row_of[y] = (uint16_t)(f >> 8);
        row_weight[y] = (uint8_t)(f & 255);
    }
    for (unsigned y = 0; y < height; ++y)
    {
        const uint32_t *top = canvas + (size_t)row_of[y] * cw;
        const uint32_t *bottom = row_of[y] + 1u < ch ? top + cw : top;
        uint32_t wy = row_weight[y];
        if (wy == 0)
            memcpy(upper, top, cw * sizeof(uint32_t));
        else
            for (unsigned x = 0; x < cw; ++x)
                upper[x] = mix(top[x], bottom[x], wy);
        for (unsigned x = 0; x < width; ++x)
        {
            unsigned sx = column[x], nx = sx + 1 < cw ? sx + 1 : sx;
            uint32_t wx = column_weight[x];
            line[x] = 0xff000000u | (wx == 0 ? upper[sx] & 0xffffffu : mix(upper[sx], upper[nx], wx));
        }
        memcpy(target + (size_t)y * screen_width, line, width * sizeof(uint32_t));
    }
}

// The canvas into display buffer index, scaled to the screen by the RSX's 2D engine with bilinear
// filtering (as PSGL resolves its frames); the flip queued after it waits for it
static void rsx_scale_canvas(int index)
{
    // The canvas's last writes out of the PPU's caches, before the RSX reads it
    __asm__ volatile("sync" ::: "memory");
    gcmTransferScale transfer;
    gcmTransferSurface surface;
    memset(&transfer, 0, sizeof(transfer));
    memset(&surface, 0, sizeof(surface));
    transfer.conversion = GCM_TRANSFER_CONVERSION_TRUNCATE;
    transfer.format = GCM_TRANSFER_SCALE_FORMAT_X8R8G8B8;
    transfer.operation = GCM_TRANSFER_OPERATION_SRCCOPY;
    transfer.clipW = screen_width;
    transfer.clipH = screen_height;
    transfer.outW = screen_width;
    transfer.outH = screen_height;
    transfer.ratioX = rsxGetFixedSint32((float)canvas_width / (float)screen_width);
    transfer.ratioY = rsxGetFixedSint32((float)canvas_height / (float)screen_height);
    transfer.inW = (u16)canvas_width;
    transfer.inH = (u16)canvas_height;
    transfer.pitch = (u16)(canvas_width * sizeof(uint32_t));
    transfer.origin = GCM_TRANSFER_ORIGIN_CENTER;
    transfer.interp = GCM_TRANSFER_INTERPOLATOR_LINEAR;
    transfer.offset = canvas_offset;
    surface.format = GCM_TRANSFER_SURFACE_FORMAT_A8R8G8B8;
    surface.pitch = (u16)(screen_width * sizeof(uint32_t));
    surface.offset = buffer_offsets[index];
    rsxSetTransferScaleMode(context, GCM_TRANSFER_MAIN_TO_LOCAL, GCM_TRANSFER_SURFACE);
    rsxSetTransferScaleSurface(context, &transfer, &surface);
}

// The frame into the back buffer, then flipped at the next vertical blank: 0, or -1
static int show_frame(void)
{
    uint32_t *target = buffers[current];
    if (target == NULL || (!rsx_scaling && frame == NULL))
        return -1;
    if (rsx_scaling)
        rsx_scale_canvas(current);
    else
        memcpy(target, frame, (size_t)screen_width * screen_height * sizeof(uint32_t));
    int flipped = gcmSetFlip(context, current), done = 0;
    if (flipped == 0)
    {
        rsxFlushBuffer(context);
        gcmSetWaitFlip(context);
        done = wait_flip();
        if (done)
            shown = 1;
    }
    current ^= 1;
    return flipped == 0 && done ? 0 : -1;
}

uint32_t *platform_canvas(void)
{
    return rsx_scaling ? mapped_canvas : plain_canvas;
}

void platform_canvas_size(int *width, int *height)
{
    *width = canvas_width;
    *height = canvas_height;
}

// With a file named "screenshot" in the app's USRDIR, each frame shown is also saved there as
// screenshot.bmp (24-bit), as vitals does: a screenshot from RPCS3 or the console
#define SCREENSHOT_SWITCH "/dev_hdd0/game/" PATCHWORK_APP_TITLE_ID "/USRDIR/screenshot"
#define SCREENSHOT_PATH "/dev_hdd0/game/" PATCHWORK_APP_TITLE_ID "/USRDIR/screenshot.bmp"

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v, p[1] = (uint8_t)(v >> 8), p[2] = (uint8_t)(v >> 16), p[3] = (uint8_t)(v >> 24);
}

static void save_screenshot(const uint32_t *canvas)
{
    static int checked, wanted;
    if (!checked)
    {
        CellFsStat status;
        wanted = cellFsStat(SCREENSHOT_SWITCH, &status) == CELL_FS_SUCCEEDED;
        checked = 1;
    }
    int fd;
    if (!wanted || cellFsOpen(SCREENSHOT_PATH, CELL_FS_O_WRONLY | CELL_FS_O_CREAT | CELL_FS_O_TRUNC, &fd, NULL, 0) !=
                       CELL_FS_SUCCEEDED)
        return;
    const uint32_t row = (uint32_t)canvas_width * 3, size = row * (uint32_t)canvas_height;
    uint8_t head[54] = {'B', 'M'};
    put32(head + 2, 54 + size);
    put32(head + 10, 54);
    put32(head + 14, 40);
    put32(head + 18, (uint32_t)canvas_width);
    put32(head + 22, (uint32_t)canvas_height);
    head[26] = 1;
    head[28] = 24;
    put32(head + 34, size);
    uint64_t written;
    cellFsWrite(fd, head, sizeof(head), &written);
    static uint8_t line[1920 * 3];
    for (int y = canvas_height - 1; y >= 0; --y)
    {
        for (int x = 0; x < canvas_width && x < 1920; ++x)
        {
            uint32_t px = canvas[y * canvas_width + x];
            line[x * 3] = (uint8_t)px, line[x * 3 + 1] = (uint8_t)(px >> 8), line[x * 3 + 2] = (uint8_t)(px >> 16);
        }
        cellFsWrite(fd, line, row, &written);
    }
    cellFsClose(fd);
}

void platform_present(void)
{
    save_screenshot(platform_canvas());
    if (!rsx_scaling)
    {
        if (!frame || !plain_canvas)
            return;
        cpu_scale(plain_canvas, frame);
    }
    if (show_frame() != 0)
    {
        static int reported;
        if (!reported)
            LOG("present: the flip failed or timed out");
        reported = 1;
    }
}

int platform_show_again(void)
{
    if (shown)
        show_frame();
    return shown;
}

void platform_display_close(void)
{
    if (context == NULL)
        return;
    if (shown)
    {
        gcmSetWaitFlip(context);
        rsxFinish(context, 1);
    }
}

int platform_pad_init(void)
{
    return cellPadInit(7);
}

unsigned platform_pad_read(int circle_confirms)
{
    // A pad's last report stays until it sends another (len 0 means nothing changed)
    static uint16_t digital1[CELL_PAD_MAX_PORT_NUM], digital2[CELL_PAD_MAX_PORT_NUM];
    static uint8_t left_x[CELL_PAD_MAX_PORT_NUM], left_y[CELL_PAD_MAX_PORT_NUM];
    CellPadInfo2 info;
    unsigned keys = 0;
    if (cellPadGetInfo2(&info) != CELL_PAD_OK)
        return 0;
    for (unsigned port = 0; port < CELL_PAD_MAX_PORT_NUM; ++port)
    {
        if ((info.port_status[port] & CELL_PAD_STATUS_CONNECTED) == 0)
        {
            digital1[port] = digital2[port] = 0;
            left_x[port] = left_y[port] = 128;
            continue;
        }
        CellPadData data;
        if (cellPadGetData(port, &data) == CELL_PAD_OK && data.len > 0)
        {
            digital1[port] = data.button[CELL_PAD_BTN_OFFSET_DIGITAL1];
            digital2[port] = data.button[CELL_PAD_BTN_OFFSET_DIGITAL2];
            left_x[port] = (uint8_t)data.button[CELL_PAD_BTN_OFFSET_ANALOG_LEFT_X];
            left_y[port] = (uint8_t)data.button[CELL_PAD_BTN_OFFSET_ANALOG_LEFT_Y];
        }
        unsigned d1 = digital1[port], d2 = digital2[port];
        // The Vita app's: the stick past three-fifths of the way
        if (d1 & CELL_PAD_CTRL_UP || left_y[port] < 50)
            keys |= KEY_UP;
        if (d1 & CELL_PAD_CTRL_DOWN || left_y[port] > 205)
            keys |= KEY_DOWN;
        if (d1 & CELL_PAD_CTRL_LEFT || left_x[port] < 50)
            keys |= KEY_LEFT;
        if (d1 & CELL_PAD_CTRL_RIGHT || left_x[port] > 205)
            keys |= KEY_RIGHT;
        if (d1 & CELL_PAD_CTRL_START)
            keys |= KEY_START;
        if (d1 & CELL_PAD_CTRL_SELECT)
            keys |= KEY_SELECT;
        if (d2 & (circle_confirms ? CELL_PAD_CTRL_CIRCLE : CELL_PAD_CTRL_CROSS))
            keys |= KEY_CONFIRM;
        if (d2 & (circle_confirms ? CELL_PAD_CTRL_CROSS : CELL_PAD_CTRL_CIRCLE))
            keys |= KEY_BACK;
        if (d2 & CELL_PAD_CTRL_TRIANGLE)
            keys |= KEY_TRIANGLE;
        if (d2 & CELL_PAD_CTRL_SQUARE)
            keys |= KEY_SQUARE;
    }
    return keys;
}

int platform_exit_requested(void)
{
    cellSysutilCheckCallback();
    // While the system draws over the app, the frame again into the back buffer and flipped, one a
    // vertical blank, as a game keeps drawing
    if ((system_menu || system_drawing) && shown)
        show_frame();
    return exit_requested;
}

void platform_sleep_ms(unsigned ms)
{
    sys_timer_usleep((uint64_t)ms * 1000);
}

uint64_t platform_now_ms(void)
{
    return sys_time_get_system_time() / 1000;
}
