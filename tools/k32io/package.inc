/* Desktop-only install transactions on a verified APPS directory. The two
 * original packages use fixed IDs. KGP2 IDs occupy a separate 8.3 namespace.
 * Paths, wildcards and unverified executables are never caller-controlled. */
enum { PK_EXE=1, PK_SOURCE=2, PK_BACKUP=4, PK_TEMP=8, PK_UPDATE=16, PK_PREVIOUS=32, PK_INVALID=64 };
enum { PK_STATUS, PK_INSTALL, PK_REPLACE, PK_REMOVE, PK_RECOVER, PK_ROLLBACK, PK_LIST };
static const char extensions[]="EXE\0KGP\0BAK\0TMP\0OLD";
typedef struct {unsigned length,hash,version;} PackageFile;
static unsigned package_u32(unsigned at){
 unsigned n;copy(&n,buffer+at,4);return n;
}
static int package_id(const char *name){
 if(name[0]!='K'||name[1]!='X')return 0;
 for(unsigned i=2;i<8;i++){
  unsigned c=name[i];
  if(!(c>='A'&&c<='Z')&&!(c>='0'&&c<='9'))return 0;
 }
 return 1;
}
/* Use our own DTA. Enumerating never invalidates an open Files cursor.
 * The list is only a set of candidate IDs; status validates their contents. */
static int package_list(Owner *o,unsigned capacity){
 char pattern[]="A:\\APPS\\KX*.*";pattern[0]+=o->drive;
 unsigned n=0;unsigned char dta[43];
 for(int next=0;;next=1){
  int e=find_entry(pattern,dta,next);
  if(e==-2||e==-18)return n;
  if(e)return -5;
  char *name=(char *)dta+30;
  if((dta[21]&0x5e)||!package_id(name)||name[8]!='.'||name[12])continue;
  unsigned i=0;while(i<5&&!same(name+9,extensions+4*i))i++;
  if(i==5)continue;
  unsigned at=0;
  for(;at<n;at+=8){
   unsigned j=0;while(j<8&&buffer[at+j]==(unsigned char)name[j])j++;
   if(j==8)break;
  }
  if(at<n)continue;
  if(n==capacity)return -28;
  copy(buffer+n,name,8);n+=8;
 }
}
static int package_header(const char *id,unsigned length,unsigned *expected,K32Package *meta){
 /* The PM32 loader still validates the ELF and its page mappings on launch.
  * FNV checks for accidental damage. It does not identify the publisher. */
 unsigned offset=package_u32(84),abi=package_u32(80);
 if(buffer[0]!='M'||buffer[1]!='Z'||package_u32(36)!=0x30100||
    (abi!=0x180101&&abi!=0x180102)||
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
 /* Match k32_plan's printable, NUL-terminated 32-byte title. */
 unsigned end=56;
 while(end<72&&buffer[end]){
  if(buffer[end]<32||buffer[end]>126)return -22;
  end++;
 }
 if(end==72)return -22;
 if(id[1]=='X'){
  unsigned features=package_u32(92);
  if(offset!=224||package_u32(160)!=0x3250474b||!package_u32(164)||package_u32(168)>10||
     !(features&32)||(features&~1007u)||((features&128)&&(features&96)!=96)||
     ((features&512)&&(!(features&256)||abi!=0x180102))||
     (abi==0x180102&&(package_u32(200)!=0x5232334b||package_u32(204)!=0x31305345)))return -22;
  if(!buffer[172]||buffer[191]||buffer[195])return -22;
  for(unsigned i=172;buffer[i];i++)if(buffer[i]<32||buffer[i]>126)return -22;
  const char *ext=(const char *)buffer+192;
  if(*ext&&!same(ext,"TXT")&&!same(ext,"BMP")&&!same(ext,"CSV"))return -22;
  if(meta){
   meta->icon=package_u32(168);meta->abi=abi&65535;meta->features=features;
   copy(meta->title,buffer+172,20);copy(meta->extension,ext,4);
  }
 }
 *expected=value;return 0;
}
static int package_read(Owner *o,const char *path,const char *id,int output,PackageFile *file,K32Package *meta){
 int h=file_open(o,path);if(h<0)return h;
 File *f=&o->file[file_index(o,h)];
 unsigned n=f->bytes,expected=0,payload=2166136261u,hash=payload,version=0;
 int e=n<96||n>65536?-22:0;
 for(unsigned at=0;!e&&at<n;){
  unsigned bytes=n-at;if(bytes>sizeof buffer)bytes=sizeof buffer;
  if(data_io(f->h,bytes,0)!=(int)bytes){e=-5;break;}
  if(!at){
   e=package_header(id,n,&expected,meta);if(e)break;
   if(id[1]=='X')version=package_u32(164);
  }
  for(unsigned i=0;i<bytes;i++){
   hash=(hash^buffer[i])*16777619u;
   if(version?(at+i<48||at+i>=56):at+i>=96)payload=(payload^buffer[i])*16777619u;
  }
  if(output>=0&&data_io(output,bytes,1)!=(int)bytes){e=-28;break;}
  at+=bytes;
 }
 if(file_close(o,h))return -117;
 if(e)return e;
 if(payload!=expected)return -22;
 *file=(PackageFile){n,hash,version};return 0;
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
 int e=package_read(o,source,id,h,&staged,0);
 if(file_close(o,key))return -117;
 if(!e)e=package_read(o,tmp,id,-1,&staged,0);
 if(!e&&!package_same(expected,&staged))e=-116;
 if(e&&remove_path(tmp))return -117;
 return e;
}
static int keep_previous(const char *backup,const char *old,unsigned flags){
 if((flags&PK_PREVIOUS)&&remove_path(old))return -117;
 return rename_path(backup,old)?-117:0;
}
static int package_request(Owner *o,K32Io *r){
 if(r->size!=sizeof *r||r->version!=1||r->reserved)return -22;
 if(!o->hdd||!fd_hdd_verified(o->drive))return -13;
 if(o->tx.phase)return -16;
 disk_access(1);
 if(r->flags==PK_LIST){
  if(r->name[0]||r->offset||!r->data||!r->bytes||r->bytes>sizeof buffer||r->bytes%8)return -22;
  return package_list(o,r->bytes);
 }
 int external=!!r->name[0];
 if(external){
  if(r->offset||r->flags>PK_ROLLBACK||!package_id(r->name)||r->name[8])return -22;
 }else if(r->offset>=2||r->flags>PK_RECOVER)return -22;
 if(r->bytes||r->data){
  if(!external||r->flags||r->bytes!=sizeof(K32Package)||!r->data)return -22;
 }
 const char *id=external?r->name:r->offset?"KGNOTES ":"KGTIMER ";
 char path[5][21];
 PackageFile file[5]={0};
 K32Package meta={0};
 unsigned stamp=2166136261u,flags=0;
 for(unsigned i=0;i<4u+external;i++){
  copy(path[i],"A:\\APPS\\",8);path[i][0]+=o->drive;
  copy(path[i]+8,id,7+external);path[i][15+external]='.';
  copy(path[i]+16+external,extensions+i*4,4);
  int attr=attributes(path[i]);
  if(attr==-2)continue;
  if(attr<0||(attr&0x5e)||(i!=1&&(attr&1)))return -13;
  int e=package_read(o,path[i],id,-1,file+i,flags?0:&meta);
  /* Don't deregister the installed program when a replacement is damaged. */
  if(e==-22&&external&&i==1&&(flags&PK_EXE)){flags|=PK_INVALID;continue;}
  if(e)return e;
  flags|=i==4?PK_PREVIOUS:1u<<i;
  stamp=(stamp^file[i].hash)*16777619u;
 }
 if((flags&3)==3&&!package_same(file,file+1))flags|=PK_UPDATE;
 if(!r->flags){
  r->exists=flags;r->length=file->length;r->hash=file->hash;r->token=stamp;
  if(r->bytes){
   meta.installed=file[0].version;meta.version=file[1].version;meta.previous=file[4].version;
   meta.bytes=file[1].length?file[1].length:file[0].length;
   copy(buffer,&meta,sizeof meta);return sizeof meta;
  }
  return 0;
 }
 if(flags!=r->exists||file->length!=r->length||file->hash!=r->hash||r->token!=stamp)return -116;
 char *exe=path[0],*source=path[1],*backup=path[2],*tmp=path[3],*old=path[4];
 if(r->flags==PK_RECOVER){
  /* Prefer the previous EXE. Finalize a staged install only when its
   * contents match the distribution. Never overwrite an existing EXE. */
  if(!(flags&(PK_BACKUP|PK_TEMP)))return -2;
  if(flags&PK_BACKUP){
   if(flags&PK_EXE){
    if(external){
     if((flags&PK_PREVIOUS)&&!package_same(file,file+1))return -117;
     if(keep_previous(backup,old,flags))return -117;
    }else if(!package_same(file,file+1)||remove_path(backup))return -117;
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
 if(r->flags==PK_REMOVE){
  if((flags&PK_PREVIOUS)&&remove_path(old))return -117;
  return remove_path(exe);
 }
 if(r->flags==PK_ROLLBACK){
  if(!(flags&PK_PREVIOUS))return -2;
  tmp=old;flags&=~PK_PREVIOUS;
 }else{
  if(!(flags&PK_SOURCE))return -2;
  if(external&&(flags&PK_EXE)&&!(flags&PK_UPDATE))return 0;
  int e=package_stage(o,source,tmp,id,file+1);if(e)return e;
 }
 /* Keep one previous release. The BAK survives a failure to rotate OLD. */
 int e=0;
 if((flags&PK_EXE)&&(e=rename_path(exe,backup)))goto failed;
 e=rename_path(tmp,exe);
 if(e){
  if((flags&PK_EXE)&&rename_path(backup,exe))return -117;
  goto failed;
 }
 if(!(flags&PK_EXE))return 0;
 if(external)return keep_previous(backup,old,flags);
 return remove_path(backup)?-117:0;
 failed:
 if(r->flags!=PK_ROLLBACK&&remove_path(tmp))return -117;
 return e;
}
