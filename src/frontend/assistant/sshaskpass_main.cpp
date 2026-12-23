// SSH_ASKPASS 辅助程序（Windows 专用，无 Qt 依赖）。
//
// 被 ssh/scp 在无 tty 需要密码时通过 CreateProcessW 调用，负责从
// 环境变量 ASSISTANT_ASKPASS_FILE 指定的临时文件读取密码并输出到 stdout。
// ssh 会通过管道捕获这里的 stdout 作为登录密码。
//
// 必须编译为真正的 PE 可执行文件（不能是 .cmd/.bat 脚本），
// 因为 Windows 原生 OpenSSH 直接用 CreateProcessW 启动 SSH_ASKPASS。

#include <cstdio>
#include <cstdlib>

int main()
{
    const char *file = std::getenv("ASSISTANT_ASKPASS_FILE");
    if (file == nullptr || file[0] == '\0')
        return 1;

    FILE *fp = nullptr;
#ifdef _MSC_VER
    if (fopen_s(&fp, file, "rb") != 0 || fp == nullptr)
        return 1;
#else
    fp = std::fopen(file, "rb");
    if (fp == nullptr)
        return 1;
#endif

    char buf[4096];
    const size_t n = std::fread(buf, 1, sizeof(buf) - 1, fp);
    std::fclose(fp);
    buf[n] = '\0';

    // 去掉末尾换行 / 回车
    size_t len = n;
    while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r'))
        buf[--len] = '\0';

    std::fputs(buf, stdout);
    std::fflush(stdout);
    return 0;
}