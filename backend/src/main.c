#include "address.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char *argv[]) {
    if (argc != 2) {
        fputs("Error: Expected exactly one virtual address.\n", stderr);
        return EXIT_FAILURE;
    }

    uint32_t address;
    /* 解析函数只在成功时写入 address，失败时提前退出以免读取未初始化的值 */
    if (!address_parse(argv[1], &address)) {
        fputs("Error: Invalid 32-bit virtual address.\n", stderr);
        return EXIT_FAILURE;
    }

    AddressParts parts = address_split(address);

    /* 打印拆分后的地址部分，保留前导零 */
    printf("Virtual Address = 0x%08" PRIX32 "\n", address);
    printf("Directory Index = 0x%03" PRIX16 "\n", parts.directory_index);
    printf("Table Index = 0x%03" PRIX16 "\n", parts.table_index);
    printf("Page Offset = 0x%03" PRIX16 "\n", parts.page_offset);

    return EXIT_SUCCESS;
}