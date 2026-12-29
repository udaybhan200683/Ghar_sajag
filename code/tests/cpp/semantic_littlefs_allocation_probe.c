/* Host allocator probe using the same LittleFS source and geometry as S3.
 * Input lengths are measured HubRuntime logical populations; the file bytes
 * are synthetic. This does not implement or qualify the durable owner. */
#include "lfs.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { BLOCK_BYTES=4096, IO_BYTES=128 };
struct memory_flash {
    uint8_t *bytes;
    unsigned reads, programs, erases;
};
static int memory_read(const struct lfs_config *cfg, lfs_block_t block,
        lfs_off_t off, void *buffer, lfs_size_t length) {
    struct memory_flash *flash=cfg->context;
    if (block>=cfg->block_count || off>BLOCK_BYTES || length>BLOCK_BYTES-off) return LFS_ERR_IO;
    memcpy(buffer,flash->bytes+(size_t)block*BLOCK_BYTES+off,length);
    ++flash->reads;
    return 0;
}
static int memory_prog(const struct lfs_config *cfg, lfs_block_t block,
        lfs_off_t off, const void *buffer, lfs_size_t length) {
    struct memory_flash *flash=cfg->context;
    if (block>=cfg->block_count || off>BLOCK_BYTES || length>BLOCK_BYTES-off) return LFS_ERR_IO;
    uint8_t *destination=flash->bytes+(size_t)block*BLOCK_BYTES+off;
    const uint8_t *source=buffer;
    for (lfs_size_t i=0;i<length;++i) {
        if ((destination[i]&source[i])!=source[i]) return LFS_ERR_IO;
        destination[i]&=source[i];
    }
    ++flash->programs;
    return 0;
}
static int memory_erase(const struct lfs_config *cfg,lfs_block_t block) {
    struct memory_flash *flash=cfg->context;
    if (block>=cfg->block_count) return LFS_ERR_IO;
    memset(flash->bytes+(size_t)block*BLOCK_BYTES,0xff,BLOCK_BYTES);
    ++flash->erases;
    return 0;
}
static int memory_sync(const struct lfs_config *cfg) { (void)cfg;return 0; }
static int write_bytes(lfs_t *fs,const char *name,size_t length,int flags) {
    lfs_file_t file;
    int status=lfs_file_open(fs,&file,name,LFS_O_WRONLY|LFS_O_CREAT|flags);
    if (status<0) return status;
    uint8_t data[512];memset(data,0x6a,sizeof(data));
    while (length) {
        lfs_size_t count=length<sizeof(data)?(lfs_size_t)length:sizeof(data);
        lfs_ssize_t actual=lfs_file_write(fs,&file,data,count);
        if (actual!=(lfs_ssize_t)count) { status=actual<0?(int)actual:LFS_ERR_IO;break; }
        length-=count;
    }
    int close_status=lfs_file_close(fs,&file);
    return status<0?status:close_status;
}
static int measure(const char *scenario,unsigned mib,size_t identities,size_t intents,size_t completion) {
    struct memory_flash flash={0};
    const size_t total=(size_t)mib*1024U*1024U;
    flash.bytes=malloc(total);
    if (!flash.bytes) return 1;
    memset(flash.bytes,0xff,total);
    struct lfs_config cfg={0};
    cfg.context=&flash;cfg.read=memory_read;cfg.prog=memory_prog;
    cfg.erase=memory_erase;cfg.sync=memory_sync;
    cfg.read_size=IO_BYTES;cfg.prog_size=IO_BYTES;cfg.block_size=BLOCK_BYTES;
    cfg.block_count=(lfs_size_t)(total/BLOCK_BYTES);cfg.cache_size=512;
    cfg.lookahead_size=128;cfg.block_cycles=512;
    lfs_t fs;
    int status=lfs_format(&fs,&cfg);
    if (status==0) status=lfs_mount(&fs,&cfg);
    if (status<0) goto done;
    /* Actual logical data lengths; other selected objects use explicit
     * conservative placeholder sizes, not purported product file contents. */
    if ((status=write_bytes(&fs,"identity.a",identities,LFS_O_TRUNC))<0 ||
        (status=write_bytes(&fs,"intent.a",intents,LFS_O_TRUNC))<0 ||
        (status=write_bytes(&fs,"application.head",65536+41,LFS_O_TRUNC))<0 ||
        (status=write_bytes(&fs,"identity.head",2048,LFS_O_TRUNC))<0 ||
        (status=write_bytes(&fs,"lifecycle",16384,LFS_O_TRUNC))<0) goto unmount;
    lfs_ssize_t selected=lfs_fs_size(&fs);
    /* Exercise simultaneous live/candidate copy and completion append. */
    if ((status=write_bytes(&fs,"intent.a",completion,LFS_O_APPEND))<0 ||
        (status=write_bytes(&fs,intents>=identities?"intent.b":"identity.b",
            intents>=identities?intents:identities,LFS_O_TRUNC))<0 ||
        (status=write_bytes(&fs,"application.head.new",65536+41,LFS_O_TRUNC))<0) goto unmount;
    lfs_ssize_t overlap=lfs_fs_size(&fs);
    if ((status=lfs_rename(&fs,"application.head.new","application.head"))<0 ||
        (status=lfs_remove(&fs,intents>=identities?"intent.a":"identity.a"))<0) goto unmount;
    if ((status=lfs_unmount(&fs))<0 || (status=lfs_mount(&fs,&cfg))<0) goto done;
    lfs_ssize_t recovered=lfs_fs_size(&fs);
    struct lfs_info info;
    const char *new_name=intents>=identities?"intent.b":"identity.b";
    const char *old_name=intents>=identities?"intent.a":"identity.a";
    if (selected<0 || overlap<0 || recovered<0 ||
        lfs_stat(&fs,new_name,&info)<0 || info.size!=(intents>=identities?intents:identities) ||
        lfs_stat(&fs,old_name,&info)!=LFS_ERR_NOENT ||
        lfs_stat(&fs,"application.head",&info)<0 || info.size!=65536+41 ||
        lfs_stat(&fs,"application.head.new",&info)!=LFS_ERR_NOENT) {
        status=LFS_ERR_IO;goto unmount;
    }
    printf("M8_LITTLEFS_ALLOCATOR %s partition=%zu selected_allocated=%zu overlap_allocated=%zu remount_allocated=%zu reads=%u programs=%u erases=%u\n",
        scenario,total,(size_t)selected*BLOCK_BYTES,(size_t)overlap*BLOCK_BYTES,
        (size_t)recovered*BLOCK_BYTES,flash.reads,flash.programs,flash.erases);
unmount:
    { int unmount_status=lfs_unmount(&fs);if (status==0) status=unmount_status; }
done:
    free(flash.bytes);
    if (status<0) fprintf(stderr,"%s LittleFS allocator probe failed: %d\n",scenario,status);
    return status<0;
}
int main(void) {
    return measure("M6_lower_amplification",4,636292,614646,323106) ||
           measure("M7_paired_sensitivity",7,636292,1853542,964418);
}
