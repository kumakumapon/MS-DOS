/* The desktop can request one of two distribution packages. A single DOS
 * dispatch owns all names until publication. No user path, stream handle,
 * wildcard or current directory participates in this transaction. */
enum { PK_EXE=1, PK_SOURCE=2, PK_BACKUP=4, PK_TEMP=8, PK_UPDATE=16 };
enum { PK_STATUS, PK_INSTALL, PK_REPLACE, PK_REMOVE, PK_RECOVER };
typedef struct {unsigned length,hash;} PackageFile;
static unsigned package_u32(unsigned at){
 unsigned n;copy(&n,buffer+at,4);return n;
}
static int package_header(const char *id,unsigned length,unsigned *expected){
 /* The PM32 loader still validates the ELF and all its mappings on launch.
  * The title carries a package ID and an FNV checksum for accidental
  * corruption of the stub/overlay. This is not a signing scheme. */
 unsigned offset=package_u32(84);
 if(buffer[0]!='M'||buffer[1]!='Z'||package_u32(36)!=0x30100||
    (package_u32(80)!=0x180101&&package_u32(80)!=0x180102)||
    offset<=96||offset>4096-4||length<offset+52||package_u32(88)!=length-offset||
    package_u32(offset)!=0x464c457f)return -22;
 unsigned value=0;
 for(unsigned i=0;i<8;i++){
  if(buffer[28+i]!="K386APP1"[i]||buffer[40+i]!=id[i]||buffer[72+i]!="K32EXE01"[i])return -22;
  unsigned c=buffer[48+i];
  if(c>='0'&&c<='9')c-='0';
  else if(c>='A'&&c<='F')c-='A'-10;
  else return -22;
  value=value*16+c;
 }
 /* Match k32_plan's printable, NUL-terminated 32-byte title. The package
  * ID and checksum occupy the first 16 bytes. */
 unsigned end=56;
 while(end<72&&buffer[end]){
  if(buffer[end]<32||buffer[end]>126)return -22;
  end++;
 }
 if(end==72)return -22;
 *expected=value;return 0;
}
static int package_read(Owner *o,const char *path,const char *id,int output,PackageFile *file){
 int h=file_open(o,path);if(h<0)return h;
 File *f=&o->file[file_index(o,h)];
 unsigned n=f->bytes,expected=0,payload=2166136261u,hash=payload;
 int e=n<96||n>65536?-22:0;
 for(unsigned at=0;!e&&at<n;){
  unsigned bytes=n-at;if(bytes>sizeof buffer)bytes=sizeof buffer;
  if(data_io(f->h,bytes,0)!=(int)bytes){e=-5;break;}
  if(!at&&(e=package_header(id,n,&expected)))break;
  for(unsigned i=0;i<bytes;i++){
   hash=(hash^buffer[i])*16777619u;
   if(at+i>=96)payload=(payload^buffer[i])*16777619u;
  }
  if(output>=0&&data_io(output,bytes,1)!=(int)bytes){e=-28;break;}
  at+=bytes;
 }
 if(file_close(o,h))return -117;
 if(e)return e;
 if(payload!=expected)return -22;
 *file=(PackageFile){n,hash};return 0;
}
static int package_same(const PackageFile *a,const PackageFile *b){
 return a->length==b->length&&a->hash==b->hash;
}
static int package_stage(Owner *o,const char *source,const char *tmp,const char *id,const PackageFile *expected){
 /* Register the writer for cleanup in case DOS refuses to close it. */
 unsigned i=0;while(i<8&&o->file[i].token)i++;
 if(i==8)return -24;
 unsigned key=token();if(!key)return -75;
 int h=open_path(tmp,1);if(h<0)return h;
 o->file[i]=(File){.token=key,.h=h,.hdd=1};
 PackageFile staged;
 int e=package_read(o,source,id,h,&staged);
 if(file_close(o,key))return -117;
 if(!e)e=package_read(o,tmp,id,-1,&staged);
 if(!e&&!package_same(expected,&staged))e=-116;
 if(e&&remove_path(tmp))return -117;
 return e;
}
static int package_request(Owner *o,K32Io *r){
 if(r->size!=sizeof *r||r->version!=1||r->reserved||r->offset>=2||
    r->flags>PK_RECOVER||r->data||r->bytes||r->name[0])return -22;
 if(!o->hdd||!fd_hdd_verified(o->drive))return -13;
 if(o->tx.phase)return -16;
 disk_access(1);
 const char *id=r->offset?"KGNOTES ":"KGTIMER ";
 char path[4][20];
 PackageFile file[4]={0};
 unsigned stamp=2166136261u,flags=0;
 for(unsigned i=0;i<4;i++){
  copy(path[i],"A:\\APPS\\",8);path[i][0]+=o->drive;
  copy(path[i]+8,id,7);path[i][15]='.';
  copy(path[i]+16,"EXE\0KGP\0BAK\0TMP"+i*4,4);
  int attr=attributes(path[i]);
  if(attr==-2)continue;
  if(attr<0||(attr&0x5e)||(i!=1&&(attr&1)))return -13;
  int e=package_read(o,path[i],id,-1,file+i);if(e)return e;
  flags|=1u<<i;
  stamp=(stamp^file[i].hash)*16777619u;
 }
 if((flags&3)==3&&!package_same(file,file+1))flags|=PK_UPDATE;
 if(!r->flags){
  r->exists=flags;r->length=file->length;r->hash=file->hash;r->token=stamp;return 0;
 }
 if(flags!=r->exists||file->length!=r->length||file->hash!=r->hash||r->token!=stamp)return -116;
 char *exe=path[0],*source=path[1],*backup=path[2],*tmp=path[3];
 if(r->flags==PK_RECOVER){
  /* Prefer the previous EXE. Finalize a staged install only when its
   * contents match the distribution. Never overwrite an existing EXE. */
  if(!(flags&(PK_BACKUP|PK_TEMP)))return -2;
  if(flags&PK_BACKUP){
   if(flags&PK_EXE){
    if(!(flags&PK_SOURCE)||!package_same(file,file+1))return -117;
    if(remove_path(backup))return -117;
   }else if(rename_path(backup,exe))return -117;
   flags|=PK_EXE;
  }
  if(!(flags&PK_TEMP))return 0;
  if(!(flags&PK_SOURCE)||!package_same(file+1,file+3))return -117;
  return flags&PK_EXE?remove_path(tmp):rename_path(tmp,exe);
 }
 if(flags&(PK_BACKUP|PK_TEMP))return -117;
 if(r->flags==PK_INSTALL){if(flags&PK_EXE)return -17;}
 else if(!(flags&PK_EXE))return -2;
 if(r->flags==PK_REMOVE)return remove_path(exe);
 if(!(flags&PK_SOURCE))return -2;
 int e=package_stage(o,source,tmp,id,file+1);if(e)return e;
 const K32IoPublish io={rename_path,remove_path};
 e=k32_io_publish(exe,tmp,backup,flags&PK_EXE,&io);
 if(e>0)return -117;
 if(e<0&&e!=-117&&remove_path(tmp))return -117;
 return e;
}
