/* SPDX-License-Identifier: ISC */
#include "mount.h"
static unsigned length(const char *s){unsigned n=0;while(s[n])++n;return n;}
static int equal(const char *a,const char *b){while(*a&&*a==*b){++a;++b;}return *a==*b;}
int vfs_prefix(const char *prefix,const char *path){
    unsigned n=length(prefix);if(!n)return 0;
    for(unsigned i=0;i<n;++i)if(prefix[i]!=path[i])return 0;
    return n==1&&prefix[0]=='/'?1:!path[n]||path[n]=='/';
}
struct filesystem *vfs_select(struct vfs_namespace *ns,const char *path,const char **relative){
    struct filesystem *f=ns->root;unsigned best=0;
    for(unsigned i=0;i<VFS_MOUNTS;++i){struct vfs_mount *m=&ns->mounts[i];
        if(m->fs.type && vfs_prefix(m->path,path)){unsigned n=length(m->path);if(n>best){best=n;f=&m->fs;}}}
    if(relative)*relative=best&&!path[best]?"/":path+best;
    return f;
}
unsigned vfs_device(const struct vfs_namespace *ns,const struct filesystem *f){
    if(f==ns->root)return 1;
    for(unsigned i=0;i<VFS_MOUNTS;++i)if(f==&ns->mounts[i].fs)return i+2;
    return 0;
}
/* resolve each component in the namespace so links and dot dot cross mounts correctly */
int vfs_resolve(struct vfs_namespace *ns,const char *path,int follow,struct filesystem **owner,struct fsnode *out){
    char work[256],prefix[256],link[256],next[256];unsigned len=length(path);
    if(!len||len>=sizeof(work)||path[0]!='/')return 0;
    for(unsigned i=0;i<=len;++i)work[i]=path[i];
    for(unsigned hop=0;hop<=8;++hop){
        unsigned pos=1,n=1;prefix[0]='/';prefix[1]=0;int restart=0;
        struct filesystem *f=ns->root;if(!fs_inode(f,f->root,out))return 0;
        while(work[pos]){
            while(work[pos]=='/')++pos;
            if(!work[pos]){if((out->mode&FS_TYPE)!=FS_DIR)return 0;break;}
            if((out->mode&FS_TYPE)!=FS_DIR)return 0;
            unsigned start=pos,old=n;while(work[pos]&&work[pos]!='/')++pos;unsigned k=pos-start;
            if(k==1&&work[start]=='.')continue;
            if(k==2&&work[start]=='.'&&work[start+1]=='.'){
                while(n>1&&prefix[n-1]!='/')--n;
                if(n>1)--n;
            }else{
                if(n+(n>1)+k>=sizeof(prefix))return 0;
                if(n>1)prefix[n++]='/';
                for(unsigned i=0;i<k;++i)prefix[n++]=work[start+i];
            }
            prefix[n]=0;const char *rel;f=vfs_select(ns,prefix,&rel);
            if(!fs_lookup(f,rel,out))return 0;
            if((out->mode&FS_TYPE)==FS_LNK&&(work[pos]||follow)){
                int l=fs_readlink(f,out,link,sizeof(link)-1);if(!l||hop==8)return 0;
                unsigned j=0;if(link[0]!='/'){for(;j<old;++j)next[j]=prefix[j];if(j>1)next[j++]='/';}
                if(j+(unsigned)l>=sizeof(next))return 0;
                for(int i=0;i<l;++i)next[j++]=link[i];
                for(unsigned i=pos;;++i){if(j==sizeof(next))return 0;next[j++]=work[i];if(!work[i])break;}
                for(unsigned i=0;i<j;++i)work[i]=next[i];
                restart=1;break;
            }
        }
        if(!restart){*owner=f;return 1;}
    }
    return 0;
}
struct filesystem *vfs_at(struct vfs_namespace *ns,const char *path){
    for(unsigned i=0;i<VFS_MOUNTS;++i)if(ns->mounts[i].fs.type&&equal(ns->mounts[i].path,path))return &ns->mounts[i].fs;
    return 0;
}
static int overlap(const struct volume *a,const struct volume *b){
    if(a->dev!=b->dev)return 0;
    return a->first<=b->first?b->first-a->first<a->count:a->first-b->first<b->count;
}
int vfs_disk_busy(const struct vfs_namespace *ns,const struct blockdev *disk){
    if(ns->root->type&&ns->root->vol.dev==disk)return 1;
    for(unsigned i=0;i<VFS_MOUNTS;++i)if(ns->mounts[i].fs.type&&ns->mounts[i].fs.vol.dev==disk)return 1;
    return 0;
}
int vfs_mount_add(struct vfs_namespace *ns,const char *path,const struct volume *vol,int rw){
    unsigned n=length(path),slot=VFS_MOUNTS;struct fsnode node;const char *rel;
    if(n<2||n>=256||path[0]!='/'||path[n-1]=='/'||vfs_prefix("/dev",path))return -22;
    /* the caller must provide a canonical nonsymlink path */
    for(unsigned i=1;i<n;){unsigned j=i;while(path[j]&&path[j]!='/')++j;unsigned k=j-i;if(!k||(k==1&&path[i]=='.')||(k==2&&path[i]=='.'&&path[i+1]=='.'))return -22;i=j+1;}
    if(overlap(&ns->root->vol,vol))return -16;
    for(unsigned i=0;i<VFS_MOUNTS;++i){struct vfs_mount *m=&ns->mounts[i];
        if(!m->fs.type){if(slot==VFS_MOUNTS)slot=i;continue;}
        if(vfs_prefix(path,m->path)||overlap(&m->fs.vol,vol))return -16;
    }
    if(slot==VFS_MOUNTS)return -28;
    struct filesystem *parent=vfs_select(ns,path,&rel);
    if(!fs_lookup(parent,rel,&node)||(node.mode&FS_TYPE)!=FS_DIR)return -20;
    struct filesystem f;if(!fs_mount(&f,vol))return -22;
    if(!fs_inode(&f,f.root,&node)||(node.mode&FS_TYPE)!=FS_DIR)return -22;
    if(rw){
        /* the syscall caller restricts experimental writes to disposable guests */
        if(!vol->dev->write||!vol->dev->flush)return -30;
        f.metadata=f.writable=1;
        if(!ufs_alloc_ready(&f))return -30;
        f.allocation=f.full_paths=1;
    }
    ns->mounts[slot].fs=f;for(unsigned i=0;i<=n;++i)ns->mounts[slot].path[i]=path[i];return 0;
}
int vfs_mount_remove(struct vfs_namespace *ns,const char *path){
    struct filesystem *f=vfs_at(ns,path);if(!f)return -22;
    for(unsigned i=0;i<VFS_MOUNTS;++i)if(ns->mounts[i].fs.type&& &ns->mounts[i].fs!=f&&vfs_prefix(path,ns->mounts[i].path))return -16;
    if(f->writable&&!volume_flush(&f->vol))return -5;
    *f=(struct filesystem){0};return 0;
}
int vfs_sync(struct vfs_namespace *ns){
    int ok=!ns->root->writable||volume_flush(&ns->root->vol);
    for(unsigned i=0;i<VFS_MOUNTS;++i){struct filesystem *f=&ns->mounts[i].fs;if(f->type&&f->writable&&!volume_flush(&f->vol))ok=0;}
    return ok;
}
