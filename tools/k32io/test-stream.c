/* Execute the actual transaction engine against an independent faultable disk. */
#define K32IO_TEST
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "driver.c"
typedef struct {char name[DOS_PATH];unsigned char *data;unsigned bytes,position,attr;int opened;} MockFile;
static unsigned corrupt_write;
static MockFile disk[24];static unsigned fail_rename,renames,short_write,fail_close,rename_mask,fail_remove;
static int find(const char *p){for(unsigned i=0;i<24;i++)if(!strcmp(disk[i].name,p))return (int)i;return -1;}
static int attributes(const char *p){int i=find(p);return i<0?-2:(int)disk[i].attr;}
static int change_dir(const char *p,unsigned remove){
 int i=find(p);
 if(remove){
  if(i<0||!(disk[i].attr&16))return -5;
  unsigned n=strlen(p);
  for(unsigned j=0;j<24;j++)if(!strncmp(p,disk[j].name,n)&&disk[j].name[n]=='\\')return -5;
  disk[i]=(MockFile){0};return 0;
 }
 if(i>=0)return -17;
 for(i=0;i<24&&disk[i].name[0];i++);
 assert(i<24);strcpy(disk[i].name,p);disk[i].attr=16;return 0;
}
static int set_dir_attributes(const char *p,unsigned attrs){int i=find(p);if(i<0)return -5;disk[i].attr=16|attrs;return 0;}
static int hide_dir(const char *p){int i=find(p);if(i<0)return -5;disk[i].attr|=2;return 0;}
static int find_entry(const char *p,unsigned char *dta,int next){
 if(!next){if(strcmp(p,"B:\\APPS\\KX*.*"))return -18;memset(dta,0,43);}
 while(dta[0]<24){
  MockFile *f=disk+dta[0]++;
  if(strncmp(f->name,"B:\\APPS\\KX",10))continue;
  dta[21]=f->attr;strcpy((char *)dta+30,f->name+8);return 0;
 }
 return -18;
}
static int close_handle(int h){if(fail_close){fail_close--;return -5;}assert(h>=0&&h<24&&disk[h].opened);disk[h].opened=0;return 0;}
static int rename_path(const char *a,const char *b){renames++;if(renames==fail_rename||(rename_mask&(1u<<renames)))return -5;int i=find(a);if(i<0||find(b)>=0)return -5;unsigned n=strlen(a);
 for(unsigned j=0;j<24;j++)if(!strncmp(a,disk[j].name,n)&&disk[j].name[n]=='\\'){
  char path[DOS_PATH];strcpy(path,b);strcat(path,disk[j].name+n);strcpy(disk[j].name,path);
 }
 strcpy(disk[i].name,b);return 0;}
static int remove_path(const char *p){if(fail_remove)return -5;int i=find(p);if(i<0||disk[i].opened)return -5;free(disk[i].data);disk[i]=(MockFile){0};return 0;}
static int open_path(const char *p,int create){int i=find(p);if(create&&i>=0)return -17;if(!create&&i<0)return -2;if(i<0){for(i=0;i<24&&disk[i].name[0];i++);assert(i<24);strcpy(disk[i].name,p);disk[i].data=calloc(1,K32_IO_LIMIT);}assert(!disk[i].opened);disk[i].opened=1;disk[i].position=0;return i;}
static int seek_handle(int h,unsigned at){assert(at<=disk[h].bytes);disk[h].position=at;return 0;}
static int size_handle(int h,unsigned *n){*n=disk[h].bytes;return 0;}
static int data_io(int h,unsigned n,int write){assert(n<=4096);MockFile *f=&disk[h];assert(f->opened);if(write){if(!n)f->bytes=f->position;if(short_write){n/=2;short_write=0;}assert(n<=K32_IO_LIMIT-f->position);memcpy(f->data+f->position,buffer,n);if(corrupt_write&&n){f->data[f->position+n-1]^=1;corrupt_write=0;}if(f->bytes<f->position+n)f->bytes=f->position+n;}else{if(n>f->bytes-f->position)n=f->bytes-f->position;memcpy(buffer,f->data+f->position,n);}f->position+=n;return (int)n;}
static unsigned digest(const void *p,unsigned n){const unsigned char *s=p;unsigned h=2166136261u;for(unsigned i=0;i<n;i++)h=(h^s[i])*16777619u;return h;}
static K32Io request(unsigned op,const char *name){K32Io r={.version=1,.size=sizeof r,.operation=op};if(name)strcpy(r.name,name);return r;}
static int commit(Owner *o,K32Io *r){int e;r->operation=K32_IO_COMMIT;do{e=dispatch(o,r);}while(e==-11);return e;}
static void abort_request(Owner *o,K32Io *r,unsigned keep){r->operation=K32_IO_ABORT;r->flags=keep;assert(!dispatch(o,r));}
static void clear(void){for(unsigned i=0;i<24;i++){free(disk[i].data);disk[i]=(MockFile){0};}memset(owners,0,sizeof owners);memset(locks,0,sizeof locks);tree=(FolderCopy){0};serial=0;fail_rename=renames=short_write=fail_close=rename_mask=fail_remove=0;}
static void save_original(void){int h=open_path("A:\\WORK\\TEST.BIN",1);memcpy(buffer,"original",8);assert(data_io(h,8,1)==8);assert(!close_handle(h));}
static K32Fs fs_request(unsigned action,const char *path,const char *destination){
 K32Fs r={.version=1,.size=sizeof r,.action=action};
 strcpy(r.path,path);strcpy(r.destination,destination);
 return r;
}
static void test_preview(void){
 clear();Owner *o=&owners[0];o->owner=1;
 assert(!change_dir("A:\\WORK\\STAGE.TMP",0));
 assert(!change_dir("A:\\WORK\\STAGE.TMP\\SUB",0));
 int file=open_path("A:\\WORK\\STAGE.TMP\\SUB\\DOC.TXT",1);
 memcpy(buffer,"preview",7);assert(data_io(file,7,1)==7&&!close_handle(file));
 K32Fs r=fs_request(K32_FS_LIST,"STAGE","SUB");r.flags=K32_FS_LIST_TMP_CONTENT;
 assert(!filesystem(o,&r));
 r=fs_request(K32_FS_TMP_OPEN,"STAGE","../DOC.TXT");assert(filesystem(o,&r)==-22);
 r=fs_request(K32_FS_TMP_OPEN,"STAGE","SUB\\DOC.BAK");assert(filesystem(o,&r)==-22);
 r=fs_request(K32_FS_TMP_OPEN,"STAGE","SUB\\DOC.TXT");assert(!filesystem(o,&r)&&r.length==7);
 K32Io request_read=request(K32_IO_READ,0);request_read.token=r.token;request_read.bytes=7;
 assert(dispatch(o,&request_read)==7&&!memcmp(buffer,"preview",7));
 K32Fs restore=fs_request(K32_FS_TREE_RECOVER,"STAGE","RESTORED");assert(filesystem(o,&restore)==-16);
 assert(!file_close(o,r.token)&&!filesystem(o,&restore));
 assert(!memcmp(disk[find("A:\\WORK\\RESTORED\\SUB\\DOC.TXT")].data,"preview",7));
}
static void test_management(Owner *o){
 K32Fs f=fs_request(K32_FS_MKDIR,"box","");
 assert(!filesystem(o,&f));
 f=fs_request(K32_FS_OPEN,"test.bin","");
 assert(!filesystem(o,&f)&&f.length==8);
 K32Fs move=fs_request(K32_FS_MOVE,"test.bin","box\\copy.bin");
 assert(filesystem(&owners[1],&move)==-16);
 assert(!file_close(o,f.token));
 assert(!filesystem(o,&move));
 assert(find("A:\\WORK\\TEST.BIN")<0&&find("A:\\WORK\\BOX\\COPY.BIN")>=0);
 f=fs_request(K32_FS_TRASH,"box","");
 assert(!filesystem(o,&f)&&attributes("A:\\WORK\\BOX")==22&&find("A:\\WORK\\BOX\\COPY.BIN")>=0);
 f=fs_request(K32_FS_RESTORE,"box","");
 assert(!filesystem(o,&f)&&attributes("A:\\WORK\\BOX")==16);
 f=fs_request(K32_FS_TRASH,"box\\copy.bin","");
 assert(!filesystem(o,&f));
 assert(attributes("A:\\WORK\\KTRASH")==18);
 f=fs_request(K32_FS_CREATE,"box\\copy.bin","");
 assert(!filesystem(o,&f));
 K32Io tx=request(K32_IO_COMMIT,0);tx.token=f.token;assert(!commit(o,&tx));
 f=fs_request(K32_FS_RESTORE,"box\\copy.bin","");
 assert(filesystem(o,&f)==-17);
 assert(remove_path("A:\\WORK\\BOX\\COPY.BIN")==0);
 assert(!filesystem(o,&f)&&find("A:\\WORK\\KTRASH\\BOX\\COPY.BIN")<0);
 int i=find("A:\\WORK\\BOX\\COPY.BIN");
 assert(i>=0&&!memcmp(disk[i].data,"original",8));
 const char *bad[]={"..\\BOOT.SYS","A:BOOT.SYS","BOX\\CON.TXT","BOX\\OLD.BAK","KTRASH\\COPY.BIN","A\\B\\C\\D"};
 for(unsigned n=0;n<sizeof bad/sizeof *bad;n++){
  f=fs_request(K32_FS_CREATE,bad[n],"");
  assert(filesystem(o,&f)==-22);
 }
 f=fs_request(K32_FS_BOOT_OPEN,"IO.SYS","");
 assert(filesystem(o,&f)==-22);
 const char original[]="FILES=20\r\nBUFFERS=8\r\nREM keep\r\n";
 const char updated[]="FILES=21\r\nBUFFERS=8\r\nREM keep\r\n";
 int h=open_path("A:\\CONFIG.SYS",1);memcpy(buffer,original,sizeof original-1);
 assert(data_io(h,sizeof original-1,1)==sizeof original-1&&!close_handle(h));
 f=fs_request(K32_FS_BOOT_WRITE,"CONFIG.SYS","");
 f.length=sizeof original-1;f.hash=digest(original,f.length)^1;
 f.flags=kg_settings_config_flags(&(KgBootSettings){.files=21,.buffers=8});
 assert(filesystem(o,&f)==-116&&find("A:\\CONFIG.TMP")<0);
 f.hash^=1;f.flags|=K32_BOOT_EMS;assert(filesystem(o,&f)==-22);
 f.flags&=~K32_BOOT_EMS;
 assert(!filesystem(o,&f)&&!f.token&&!f.flags);
 assert(!memcmp(disk[find("A:\\CONFIG.SYS")].data,updated,sizeof updated-1));
 assert(find("A:\\CONFIG.TMP")<0&&find("A:\\CONFIG.BAK")<0);
 f.hash=digest(updated,sizeof updated-1);f.flags=kg_settings_config_flags(&(KgBootSettings){.files=22,.buffers=8});
 fail_rename=renames+2;assert(filesystem(o,&f)==-5);
 assert(find("A:\\CONFIG.TMP")>=0&&!memcmp(disk[find("A:\\CONFIG.SYS")].data,updated,sizeof updated-1));
}
static void test_folders(void){
 clear();Owner *o=&owners[0];o->owner=1;owners[1].owner=2;
 K32Fs r=fs_request(K32_FS_MKDIR,"BOX","");
 assert(!filesystem(o,&r));
 r=fs_request(K32_FS_TREE_BEGIN,"BOX","BOX\\CHILD");
 assert(filesystem(o,&r)==-22);
 r=fs_request(K32_FS_TREE_BEGIN,"BOX","COPY");
 assert(!filesystem(o,&r)&&attributes("A:\\WORK\\COPY.TMP")==16);
 r=fs_request(K32_FS_MOVE,"BOX","OTHER");
 assert(filesystem(&owners[1],&r)==-16);
 r=fs_request(K32_FS_TREE_CREATE,"FILE.TXT","");
 assert(!filesystem(o,&r));
 K32Io write=request(K32_IO_WRITE,0);write.token=r.token;write.bytes=3;
 memcpy(buffer,"new",3);assert(dispatch(o,&write)==3&&!commit(o,&write));
 r=fs_request(K32_FS_TREE_PUBLISH,"","");
 assert(!filesystem(o,&r)&&find("A:\\WORK\\COPY\\FILE.TXT")>=0);
 assert(find("A:\\WORK\\COPY.TMP")<0&&attributes("A:\\WORK\\BOX")==16);
 r=fs_request(K32_FS_TREE_BEGIN,"COPY","MOVED");r.flags=K32_FS_TREE_MOVE;
 assert(!filesystem(o,&r));
 r=fs_request(K32_FS_TREE_PUBLISH,"","");fail_rename=renames+1;
 assert(filesystem(o,&r)<0&&attributes("A:\\WORK\\COPY")==16);
 assert(find("A:\\WORK\\COPY\\FILE.TXT")>=0&&attributes("A:\\WORK\\MOVED.TMP")==16);
 r=fs_request(K32_FS_TREE_CANCEL,"","");
 assert(!filesystem(o,&r)&&!tree.owner);
 r=fs_request(K32_FS_LIST,"MOVED","");r.flags=K32_FS_LIST_TMP_CONTENT;
 unsigned prior=renames;assert(!filesystem(o,&r));
 assert(attributes("A:\\WORK\\MOVED.TMP")==16&&renames==prior);
 r=fs_request(K32_FS_LIST,"..\\MOVED","");r.flags=K32_FS_LIST_TMP_CONTENT;
 assert(filesystem(o,&r)==-22);
 r=fs_request(K32_FS_LIST,"COPY","");r.flags=K32_FS_LIST_TMP_CONTENT;
 assert(filesystem(o,&r)==-2);
}
/* Only this test drive models a verified HDD. */
int fd_hdd_verified(unsigned drive){return drive==1;}
static unsigned package_fixture(const char *path,const char *id,unsigned bytes,unsigned revision){
 int h=open_path(path,1);assert(h>=0);
 unsigned char *p=disk[h].data;disk[h].bytes=bytes;
 memcpy(p,"MZ",2);p[8]=6;p[24]=96;
 memcpy(p+28,"K386APP1",8);p[37]=1;p[38]=3;memcpy(p+40,id,8);
 memcpy(p+72,"K32EXE01",8);p[80]=1;p[81]=1;p[82]=24;
 unsigned at=144,size=bytes-at;
 memcpy(p+84,&at,4);memcpy(p+88,&size,4);
 memcpy(p+at,"\177ELF",4);p[bytes-1]=revision;
 snprintf((char *)p+48,9,"%08X",digest(p+96,bytes-96));
 assert(!close_handle(h));
 return digest(p,bytes);
}
static void test_packages(void){
 const char *src="B:\\APPS\\KGTIMER.KGP",*exe="B:\\APPS\\KGTIMER.EXE";
 const char *tmp="B:\\APPS\\KGTIMER.TMP",*bak="B:\\APPS\\KGTIMER.BAK";
 clear();Owner *o=owners;
 K32Io r=request(K32_IO_PACKAGE,0);
 assert(dispatch(o,&r)==-13);
 o->hdd=1;assert(dispatch(o,&r)==-13);
 o->drive=1;
 r.offset=2;assert(dispatch(o,&r)==-22);
 r.offset=0;r.name[0]='X';assert(dispatch(o,&r)==-22);
 r.name[0]=0;r.flags=5;assert(dispatch(o,&r)==-22);
 r.flags=0;assert(!dispatch(o,&r)&&!r.exists);
 r.flags=PK_INSTALL;assert(dispatch(o,&r)==-2);
 /* A wrong ID, malformed overlay, oversized file or corrupt payload cannot
  * be promoted into APPS. No fallback to the first drive is allowed. */
 package_fixture(src,"KGNOTES ",1024,1);
 r.flags=0;assert(dispatch(o,&r)==-22&&!handles(o));assert(!remove_path(src));
 package_fixture(src,"KGTIMER ",65537,1);
 assert(dispatch(o,&r)==-22&&!handles(o));assert(!remove_path(src));
 unsigned a=package_fixture(src,"KGTIMER ",65536,1);
 MockFile *f=disk+find(src);f->attr=33;f->data[65535]^=1;
 assert(dispatch(o,&r)==-22&&!handles(o));f->data[65535]^=1;
 f->data[84]=48;assert(dispatch(o,&r)==-22);f->data[84]=144;
 memset(f->data+56,' ',16);
 assert(dispatch(o,&r)==-22&&!handles(o)&&find(exe)<0);
 f->data[71]=0;f->data[70]=31;
 assert(dispatch(o,&r)==-22&&!handles(o));
 memset(f->data+56,0,16);
 assert(!dispatch(o,&r)&&r.exists==PK_SOURCE&&!r.length&&!r.hash);
 r.flags=PK_INSTALL;
 short_write=1;assert(dispatch(o,&r)==-28&&!handles(o)&&find(tmp)<0&&find(exe)<0);
 corrupt_write=1;assert(dispatch(o,&r)==-22&&!handles(o)&&find(tmp)<0&&find(exe)<0);
 assert(!dispatch(o,&r));assert(dispatch(o,&r)==-116);
 r.flags=0;assert(!dispatch(o,&r)&&r.exists==3&&r.length==65536&&r.hash==a);
 r.flags=PK_REPLACE;assert(!dispatch(o,&r));
 /* Replacing only the distribution package invalidates a pending command. */
 assert(!remove_path(src));unsigned b=package_fixture(src,"KGTIMER ",8193,2);
 assert(dispatch(o,&r)==-116);
 r.flags=0;assert(!dispatch(o,&r)&&r.exists==(3|PK_UPDATE)&&r.hash==a);
 r.flags=PK_REPLACE;
 renames=0;fail_rename=2;
 assert(dispatch(o,&r)==-5&&find(bak)<0&&find(tmp)<0);
 assert(digest(disk[find(exe)].data,65536)==a);
 renames=fail_rename=0;rename_mask=(1u<<2)|(1u<<3);
 assert(dispatch(o,&r)==-117&&find(exe)<0&&find(tmp)>=0&&find(bak)>=0);
 rename_mask=0;r.flags=0;assert(!dispatch(o,&r)&&r.exists==(PK_BACKUP|PK_SOURCE|PK_TEMP));
 r.flags=PK_INSTALL;assert(dispatch(o,&r)==-117);
 r.flags=PK_RECOVER;assert(!dispatch(o,&r)&&find(tmp)<0&&find(bak)<0);
 r.flags=0;assert(!dispatch(o,&r)&&r.hash==a);
 r.flags=PK_REPLACE;fail_remove=1;
 assert(dispatch(o,&r)==-117&&find(bak)>=0&&find(exe)>=0);
 fail_remove=0;r.flags=0;assert(!dispatch(o,&r)&&r.hash==b&&r.exists==7);
 r.flags=PK_RECOVER;assert(!dispatch(o,&r)&&find(bak)<0);
 r.flags=0;assert(!dispatch(o,&r)&&r.hash==b&&r.length==8193);
 r.flags=PK_REMOVE;assert(!dispatch(o,&r)&&find(exe)<0&&find(src)>=0);
 package_fixture(tmp,"KGTIMER ",8193,2);
 r.flags=0;assert(!dispatch(o,&r)&&r.exists==(PK_SOURCE|PK_TEMP));
 r.flags=PK_RECOVER;assert(!dispatch(o,&r)&&find(tmp)<0&&find(exe)>=0);
 /* Neither an unrelated namesake nor a reserved backup may be erased. */
 package_fixture(bak,"KGNOTES ",8193,3);
 r.flags=0;assert(dispatch(o,&r)==-22&&find(bak)>=0&&find(exe)>=0);
 assert(!remove_path(bak));
 disk[find(exe)].data[40]='X';r.flags=PK_REMOVE;
 assert(dispatch(o,&r)==-22&&find(exe)>=0);
 r.offset=1;r.flags=0;
 package_fixture("B:\\APPS\\KGNOTES.KGP","KGNOTES ",4096,0);
 assert(!dispatch(o,&r)&&r.exists==PK_SOURCE);
 r.flags=PK_INSTALL;assert(!dispatch(o,&r)&&find("B:\\APPS\\KGNOTES.EXE")>=0);
 fail_close=1;r.flags=0;
 assert(dispatch(o,&r)==-117&&handles(o)==1);
 assert(!cleanup(o)&&!handles(o)&&find("B:\\APPS\\KGNOTES.EXE")>=0);
 clear();
 puts("verified packages: two IDs, stale updates, readback, rollback, recovery and removal PASS");
}
static K32Package package_status(Owner *o,K32Io *r){
 r->flags=0;r->data=1;r->bytes=sizeof(K32Package);
 assert(dispatch(o,r)==sizeof(K32Package));
 K32Package meta;memcpy(&meta,buffer,sizeof meta);r->data=r->bytes=0;
 return meta;
}
static void tag(MockFile *f){
 unsigned h=digest(f->data,48);
 for(unsigned i=56;i<f->bytes;i++)h=(h^f->data[i])*16777619u;
 snprintf((char *)f->data+48,9,"%08X",h);
}
static void test_external(const char *fixture){
 const char *src="B:\\APPS\\KXCSV001.KGP",*exe="B:\\APPS\\KXCSV001.EXE";
 const char *tmp="B:\\APPS\\KXCSV001.TMP",*bak="B:\\APPS\\KXCSV001.BAK",*old="B:\\APPS\\KXCSV001.OLD";
 clear();
 Owner *o=owners;o->owner=1;o->hdd=1;o->drive=1;
 K32Io list=request(K32_IO_PACKAGE,0);list.flags=PK_LIST;list.data=1;
 list.bytes=4097;assert(dispatch(o,&list)==-22);
 list.bytes=4096;assert(!dispatch(o,&list));
 int h=open_path(src,1);assert(h>=0);
 MockFile *f=disk+h;FILE *kgp=fopen(fixture,"rb");assert(kgp);
 f->bytes=fread(f->data,1,65536,kgp);assert(feof(kgp)&&f->bytes>4096&&f->bytes<65536);
 fclose(kgp);
 assert(!close_handle(h));f->attr=33;
 unsigned first=digest(f->data,f->bytes);
 /* A malformed ID, unsupported ABI, invalid extension and foreign EXE
  * cannot grant permission to overwrite any file. */
 K32Io r=request(K32_IO_PACKAGE,"KX/../AB");assert(dispatch(o,&r)==-22);
 r=request(K32_IO_PACKAGE,"KXCSV001");r.bytes=4096;r.data=1;assert(dispatch(o,&r)==-22);
 r.data=r.bytes=0;
 f->data[80]=3;tag(f);assert(dispatch(o,&r)==-22);
 f->data[80]=2;memcpy(f->data+192,"EXE",3);tag(f);assert(dispatch(o,&r)==-22);
 memcpy(f->data+192,"CSV",3);f->data[92]|=16;tag(f);assert(dispatch(o,&r)==-22);
 f->data[92]&=~16;tag(f);assert(digest(f->data,f->bytes)==first);
 int collision=open_path(exe,1);assert(!close_handle(collision));
 assert(dispatch(o,&r)==-22);assert(!remove_path(exe));
 K32Package m=package_status(o,&r);
 assert(!m.installed&&m.version==1&&!m.previous&&m.abi==258&&m.features==295&&m.icon==4);
 assert(m.bytes==f->bytes&&!strcmp(m.title,"CSV Viewer")&&!strcmp(m.extension,"CSV"));
 assert(r.exists==PK_SOURCE);
 r.flags=PK_INSTALL;
 short_write=1;assert(dispatch(o,&r)==-28&&find(tmp)<0&&find(exe)<0);
 assert(!dispatch(o,&r)&&!handles(o));
 assert(dispatch(o,&list)==8&&!memcmp(buffer,"KXCSV001",8));
 int second=open_path("B:\\APPS\\KXCSV002.KGP",1);assert(!close_handle(second));
 list.bytes=8;assert(dispatch(o,&list)==-28);
 list.bytes=4096;assert(dispatch(o,&list)==16);
 assert(!remove_path("B:\\APPS\\KXCSV002.KGP"));
 m=package_status(o,&r);assert(r.hash==first&&m.installed==1);
 f->data[164]=2;r.flags=PK_REPLACE;assert(dispatch(o,&r)==-116);
 m=package_status(o,&r);assert(r.exists==(PK_EXE|PK_INVALID)&&m.installed==1&&!m.version);
 tag(f);
 m=package_status(o,&r);assert(r.exists==(PK_EXE|PK_SOURCE|PK_UPDATE)&&m.installed==1&&m.version==2);
 r.flags=PK_REPLACE;
 /* Two failed renames leave the old program recoverable through BAK. */
 renames=0;rename_mask=(1u<<2)|(1u<<3);
 assert(dispatch(o,&r)==-117&&find(bak)>=0&&find(tmp)>=0&&find(exe)<0);
 rename_mask=0;m=package_status(o,&r);r.flags=PK_RECOVER;
 assert(!dispatch(o,&r)&&find(bak)<0&&find(tmp)<0);
 m=package_status(o,&r);assert(m.installed==1&&r.hash==first);
 /* Failure during backup rotation leaves EXE published and BAK intact. */
 renames=0;fail_rename=3;r.flags=PK_REPLACE;
 assert(dispatch(o,&r)==-117&&find(bak)>=0&&find(exe)>=0);
 fail_rename=0;m=package_status(o,&r);r.flags=PK_RECOVER;assert(!dispatch(o,&r));
 m=package_status(o,&r);assert(m.previous==1&&m.installed==2);
 assert(!remove_path(src)); /* Independent of the installation source. */
 assert(dispatch(o,&list)==8);
 m=package_status(o,&r);assert(m.previous==1&&!m.version&&m.installed==2);
 r.flags=PK_ROLLBACK;renames=0;fail_rename=2;
 assert(dispatch(o,&r)==-5&&find(old)>=0&&find(exe)>=0);
 fail_rename=0;assert(!dispatch(o,&r));
 m=package_status(o,&r);assert(m.installed==1&&m.previous==2&&r.hash==first);
 r.flags=PK_REMOVE;assert(!dispatch(o,&r)&&!handles(o)&&find(old)<0&&find(exe)<0);
 assert(!dispatch(o,&list));
 clear();puts("KGP2: packer, enumeration, install, update failures, explicit recovery, rollback, removal PASS");
}
static void test_dos_paths(void){
 clear();Owner *o=owners;
 assert(!change_dir("A:\\WORK\\DOS",0));
 K32Io r=request(K32_IO_BEGIN,"");
 strcpy((char *)buffer,"A:\\WORK\\DOS\\DOS1.CSV");
 assert(!dos_path_request(o,&r));
 r.operation=K32_IO_WRITE;r.bytes=5;memcpy(buffer,"first",5);
 assert(dispatch(o,&r)==5&&!commit(o,&r));
 r=request(K32_IO_BEGIN,"");r.flags=2;
 strcpy((char *)buffer,"A:\\WORK\\DOS\\DOS1.CSV");
 assert(!dos_path_request(o,&r));
 r.flags=0;r.operation=K32_IO_SEEK;r.offset=2;assert(edit_io(o,&r)==2);
 r.operation=K32_IO_WRITE;r.bytes=0;assert(!edit_io(o,&r)&&!commit(o,&r));
 assert(disk[find("A:\\WORK\\DOS\\DOS1.CSV")].bytes==2);
 r=request(K32_IO_BEGIN,"");r.flags=4;
 strcpy((char *)buffer,"A:\\WORK\\DOS\\DOS1.CSV");
 strcpy((char *)buffer+256,"A:\\WORK\\AUTOEXEC.BAT");
 assert(dos_path_request(o,&r)<0);
 strcpy((char *)buffer+256,"A:\\WORK\\DOS2.DAT");
 int collision=open_path("A:\\WORK\\DOS2.DAT",1);
 assert(collision>=0&&!close_handle(collision));
 assert(dos_path_request(o,&r)==-17);
 assert(find("A:\\WORK\\DOS\\DOS1.CSV")>=0&&!remove_path("A:\\WORK\\DOS2.DAT"));
 assert(!dos_path_request(o,&r));
 r.flags=3;strcpy((char *)buffer,"A:\\WORK\\DOS2.DAT");
 assert(!dos_path_request(o,&r)&&find("A:\\WORK\\KTRASH\\DOS2.DAT")>=0);
 clear();
}
static void test_dos_limit(void){
 test_dos_paths();
 clear();
 Owner *o=&owners[0];K32Io r=request(K32_IO_BEGIN,"DOSBIG.TXT");
 int h=open_path("A:\\WORK\\DOSBIG.TXT",1);
 memset(buffer,'B',4096);
 for(int i=0;i<32;i++)assert(data_io(h,4096,1)==4096);
 assert(!close_handle(h)&&!begin_update(o,&r,1));
 r.operation=K32_IO_SEEK;r.hash=2;r.offset=(unsigned)-1;
 assert(edit_io(o,&r)==131071);
 r.operation=K32_IO_WRITE;r.bytes=2;assert(edit_io(o,&r)==-27);
 abort_request(o,&r,0);
 r=request(K32_IO_BEGIN,"DOSBIG.TXT");
 assert(!begin_update(o,&r,1));
 r.operation=K32_IO_SEEK;r.offset=131071;assert(edit_io(o,&r)==131071);
 r.operation=K32_IO_WRITE;r.bytes=1;buffer[0]='Z';
 assert(edit_io(o,&r)==1&&!commit(o,&r));
 int i=find("A:\\WORK\\DOSBIG.TXT");
 assert(disk[i].bytes==131072&&disk[i].data[131071]=='Z');
 disk[i].bytes++;
 r=request(K32_IO_BEGIN,"DOSBIG.TXT");
 assert(begin_update(o,&r,1)==-27&&!handles(o));
 clear();
}
static void test_dos_replace(void){
 test_dos_limit();
 clear();
 Owner *o=&owners[0];K32Io r=request(K32_IO_BEGIN,"DOSNOTE.TXT");
 assert(begin_replace(o,&r)==-2);
 const char *target="A:\\WORK\\DOSNOTE.TXT";
 int h=open_path(target,1);
 memset(buffer,'A',4096);
 assert(data_io(h,4096,1)==4096&&data_io(h,4096,1)==4096&&!close_handle(h));
 assert(!begin_replace(o,&r)&&r.length==8192);
 K32Io peer=request(K32_IO_BEGIN,"DOSNOTE.TXT");
 assert(dispatch(&owners[1],&peer)==-16);
 abort_request(o,&r,0);
 r=request(K32_IO_BEGIN,"DOSNOTE.TXT");
 assert(!begin_update(o,&r,1));
 r.operation=K32_IO_SEEK;r.offset=4095;
 assert(edit_io(o,&r)==4095);
 memcpy(buffer,"XY",2);r.operation=K32_IO_WRITE;r.bytes=2;
 assert(edit_io(o,&r)==2);
 r.operation=K32_IO_SEEK;r.hash=1;r.offset=(unsigned)-3;
 assert(edit_io(o,&r)==4094);
 r.operation=K32_IO_READ;r.bytes=4;
 assert(edit_io(o,&r)==4&&!memcmp(buffer,"AXYA",4));
 r.operation=K32_IO_SEEK;r.hash=2;r.offset=1;
 assert(edit_io(o,&r)<0);
 r.offset=0;assert(edit_io(o,&r)==8192);
 r.operation=K32_IO_WRITE;r.bytes=1;buffer[0]='!';
 assert(edit_io(o,&r)==1&&!commit(o,&r));
 assert(disk[find(target)].bytes==8193&&disk[find(target)].data[8192]=='!');
 disk[find(target)].bytes=8192;
 r=request(K32_IO_BEGIN,"DOSNOTE.TXT");
 assert(!begin_update(o,&r,1));
 disk[find(target)].data[4100]='B';
 assert(commit(o,&r)==-116);
 abort_request(o,&r,0);
 assert(disk[find(target)].bytes==8192&&disk[find(target)].data[4100]=='B');
 r=request(K32_IO_BEGIN,"DOSNOTE.TXT");
 assert(!begin_replace(o,&r));
 r.operation=K32_IO_WRITE;r.bytes=3;memcpy(buffer,"new",3);
 assert(dispatch(o,&r)==3);
 fail_rename=renames+2;
 assert(commit(o,&r)<0);
 assert(disk[find(target)].bytes==8192&&disk[find(target)].data[4100]=='B');
 abort_request(o,&r,0);
 r=request(K32_IO_BEGIN,"DOSNOTE.TXT");
 assert(!begin_replace(o,&r));
 r.operation=K32_IO_WRITE;r.bytes=3;memcpy(buffer,"new",3);
 assert(dispatch(o,&r)==3&&!commit(o,&r));
 assert(disk[find(target)].bytes==3&&!memcmp(disk[find(target)].data,"new",3));
 assert(!handles(o)&&find("A:\\WORK\\DOSNOTE.TMP")==-1&&find("A:\\WORK\\DOSNOTE.BAK")==-1);
 clear();
}
static void test_dos_create(void){
 clear();
 K32Io dos=request(K32_IO_BEGIN,"DOSNOTE.TXT"),pm=dos;
 assert(!begin(&owners[0],&dos,0,1));
 assert(dispatch(&owners[1],&pm)==-16);
 abort_request(&owners[0],&dos,0);
 assert(find("A:\\WORK\\DOSNOTE.TMP")==-1);
 assert(!dispatch(&owners[1],&pm));
 dos=request(K32_IO_BEGIN,"DOSNOTE.TXT");
 assert(begin(&owners[0],&dos,0,1)==-16);
 assert(!commit(&owners[1],&pm));
 assert(begin(&owners[0],&dos,0,1)==-17);
 assert(!handles(&owners[0])&&!handles(&owners[1]));
 clear();
}
int main(int argc,char **argv){
 test_dos_create();test_dos_replace();
 assert(argc==2);
 test_external(argv[1]);
 test_packages();
 test_preview();
 test_folders();
 clear();
 char p[24];assert(!k32_io_path(1,"abc.bin",2,p)&&!strcmp(p,"B:\\WORK\\ABC.BAK"));
 const char *bad[]={"CON.BIN","../X.BIN","A:TEST.BIN","A.TMP","A.BAK","TOOLONGNAME.BIN","A"};for(unsigned i=0;i<sizeof bad/sizeof *bad;i++)assert(k32_io_path(0,bad[i],0,p)==-22);
 Owner *o=&owners[0];K32Io r=request(K32_IO_BEGIN,"TEST.BIN");assert(!dispatch(o,&r));unsigned token=r.token;
 K32Io other=request(K32_IO_BEGIN,"TEST.DIC");assert(dispatch(&owners[1],&other)==-16);other=request(K32_IO_WRITE,0);other.token=token;assert(dispatch(&owners[1],&other)==-9);
 for(unsigned at=0;at<70001;){unsigned n=70001-at;if(n>4096)n=4096;for(unsigned i=0;i<n;i++)buffer[i]=(unsigned char)((at+i)*37+11);r.operation=K32_IO_WRITE;r.bytes=n;assert(dispatch(o,&r)==(int)n);at+=n;}
 assert(!commit(o,&r));int i=find("A:\\WORK\\TEST.BIN");assert(i>=0&&disk[i].bytes==70001);for(unsigned j=0;j<70001;j++)assert(disk[i].data[j]==(unsigned char)(j*37+11));assert(!handles(o));
 clear();save_original();o=&owners[0];r=request(K32_IO_BEGIN,"TEST.BIN");r.exists=1;r.length=8;r.hash=digest("original",8)^1;assert(!dispatch(o,&r));r.operation=K32_IO_WRITE;r.bytes=3;memcpy(buffer,"new",3);assert(dispatch(o,&r)==3);assert(commit(o,&r)==-116);assert(!memcmp(disk[find("A:\\WORK\\TEST.BIN")].data,"original",8));abort_request(o,&r,1);assert(find("A:\\WORK\\TEST.TMP")>=0);
 K32Io recovery=request(K32_IO_RECOVER,"TEST.BIN");recovery.flags=1;recovery.exists=1;recovery.length=3;recovery.hash=digest("new",3);recovery.bytes=9;memcpy(buffer,"SAVED.BIN",9);assert(!dispatch(o,&recovery));assert(find("A:\\WORK\\TEST.TMP")==-1&&find("A:\\WORK\\SAVED.BIN")>=0);
 clear();save_original();o=&owners[0];r=request(K32_IO_BEGIN,"TEST.BIN");r.exists=1;r.length=8;r.hash=digest("original",8);assert(!dispatch(o,&r));r.operation=K32_IO_WRITE;r.bytes=10;short_write=1;assert(dispatch(o,&r)==-28);assert(commit(o,&r)==-117);assert(!cleanup(o));assert(find("A:\\WORK\\TEST.TMP")>=0&&!disk[find("A:\\WORK\\TEST.TMP")].opened);assert(!memcmp(disk[find("A:\\WORK\\TEST.BIN")].data,"original",8));
 for(unsigned failure=1;failure<=3;failure++){
  clear();save_original();o=&owners[0];r=request(K32_IO_BEGIN,"TEST.BIN");r.exists=1;r.length=8;r.hash=digest("original",8);assert(!dispatch(o,&r));r.operation=K32_IO_WRITE;r.bytes=3;memcpy(buffer,"new",3);assert(dispatch(o,&r)==3);fail_rename=failure;int e=commit(o,&r);
  if(failure<=2){assert(e==-5);assert(!memcmp(disk[find("A:\\WORK\\TEST.BIN")].data,"original",8));abort_request(o,&r,1);}else assert(!e);
  assert(!handles(o));
 }
 clear();o=&owners[0];r=request(K32_IO_BEGIN,"TEST.BIN");assert(!dispatch(o,&r));fail_close=1;r.operation=K32_IO_ABORT;assert(dispatch(o,&r)==-117&&handles(o)==1);assert(!cleanup(o)&&!handles(o));
 clear();save_original();o=&owners[0];r=request(K32_IO_BEGIN,"TEST.BIN");r.exists=1;r.length=8;r.hash=digest("original",8);assert(!dispatch(o,&r));r.operation=K32_IO_WRITE;r.bytes=3;memcpy(buffer,"new",3);assert(dispatch(o,&r)==3);rename_mask=(1u<<2)|(1u<<3);assert(commit(o,&r)==-117);assert(find("A:\\WORK\\TEST.BIN")==-1&&!memcmp(disk[find("A:\\WORK\\TEST.BAK")].data,"original",8));assert(!cleanup(o)&&find("A:\\WORK\\TEST.TMP")>=0);
 clear();save_original();o=&owners[0];r=request(K32_IO_BEGIN,"TEST.BIN");r.exists=1;r.length=8;r.hash=digest("original",8);assert(!dispatch(o,&r));r.operation=K32_IO_WRITE;r.bytes=3;memcpy(buffer,"new",3);assert(dispatch(o,&r)==3);fail_remove=1;assert(commit(o,&r)==1);assert(!memcmp(disk[find("A:\\WORK\\TEST.BIN")].data,"new",3)&&!memcmp(disk[find("A:\\WORK\\TEST.BAK")].data,"original",8));
 clear();o=&owners[0];serial=0x07ffffff;r=request(K32_IO_BEGIN,"LAST.BIN");assert(dispatch(o,&r)==-75&&!handles(o));
 clear();save_original();test_management(&owners[0]);
 clear();puts("common I/O: >64 KiB, locks, generations, stale revisions, short writes, recovery, rename failures and close retry PASS");return 0;
}
