#include "ff.h"

#include <stdlib.h>

#include "soc_osal.h"

#if FF_FS_REENTRANT
static osal_mutex g_fatfs_mutex[FF_VOLUMES + 1];
static uint8_t g_fatfs_mutex_ready[FF_VOLUMES + 1];

int ff_mutex_create(int vol)
{
    if (vol < 0 || vol > FF_VOLUMES) {
        return 0;
    }
    if (g_fatfs_mutex_ready[vol]) {
        return 1;
    }
    if (osal_mutex_init(&g_fatfs_mutex[vol]) != OSAL_SUCCESS) {
        return 0;
    }
    g_fatfs_mutex_ready[vol] = 1;
    return 1;
}

void ff_mutex_delete(int vol)
{
    if (vol < 0 || vol > FF_VOLUMES || !g_fatfs_mutex_ready[vol]) {
        return;
    }
    osal_mutex_destroy(&g_fatfs_mutex[vol]);
    g_fatfs_mutex_ready[vol] = 0;
}

int ff_mutex_take(int vol)
{
    if (vol < 0 || vol > FF_VOLUMES || !g_fatfs_mutex_ready[vol]) {
        return 0;
    }
    return (osal_mutex_lock_timeout(&g_fatfs_mutex[vol], FF_FS_TIMEOUT) == OSAL_SUCCESS) ? 1 : 0;
}

void ff_mutex_give(int vol)
{
    if (vol < 0 || vol > FF_VOLUMES || !g_fatfs_mutex_ready[vol]) {
        return;
    }
    osal_mutex_unlock(&g_fatfs_mutex[vol]);
}
#endif

void *ff_memalloc(UINT msize)
{
    return osal_kmalloc(msize, OSAL_GFP_ATOMIC);
}

void ff_memfree(void *mblock)
{
    osal_kfree(mblock);
}
