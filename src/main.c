#include <genesis.h>

int main(bool hard)
{
    VDP_drawText("SONIC OVERDRIVE!", 12, 13);

    while(TRUE)
    {
        SYS_doVBlankProcess();
    }
    return 0;
}
