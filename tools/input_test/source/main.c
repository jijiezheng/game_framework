// input_test.c —— 输入诊断 v4：打印 HID 初始化 IPC 返回码
#include <stdio.h>
#include <switch.h>

int main(int argc, char **argv) {
    consoleInit(NULL);

    // 记录 HID 服务调用的返回码，0 表示成功
    Result rcInit = hidInitialize();
    Result rcStyle = hidSetSupportedNpadStyleSet(0x1FF);

    while (appletMainLoop()) {
        consoleClear();
        printf("=== hid init check v4 ===\n");
        printf("hidInitialize   = 0x%08x\n", rcInit);
        printf("setStyleSet     = 0x%08x\n", rcStyle);
        printf("style(Handheld) = 0x%08x\n", hidGetNpadStyleSet(HidNpadIdType_Handheld));
        printf("style(No1)      = 0x%08x\n", hidGetNpadStyleSet(HidNpadIdType_No1));
        printf("applet=%d focus=%d mode=%d\n",
               (int)appletGetAppletType(), (int)appletGetFocusState(),
               (int)appletGetOperationMode());
        printf("\n0x00000000 = OK, else = error\n");
        printf("press + to exit\n");
        consoleUpdate(NULL);
        svcSleepThread(200000000ULL);
    }

    consoleExit(NULL);
    return 0;
}
