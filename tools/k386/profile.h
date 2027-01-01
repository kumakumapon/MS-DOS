#ifndef K386_PROFILE_H
#define K386_PROFILE_H
typedef struct { unsigned char active,priority,mib,mode; } K386Profile;

/* Exact DOS basename and three decimal digits. Last valid record wins. */
static inline K386Profile profile_read(const unsigned char *data,unsigned size,const char *name){
    K386Profile result={0};
    for(unsigned i=0;i<size;){
        unsigned start=i,n=0;
        while(i<size&&data[i]!='\r'&&data[i]!='\n')i++;
        unsigned end=i++;
        while(name[n]&&start+n<end){
            unsigned c=data[start+n];
            if(c>='a'&&c<='z')c-=32;
            if(c!=(unsigned char)name[n])break;
            n++;
        }
        if(!n||name[n]||end-start!=n+6)continue;
        const unsigned char *p=data+start+n;
        if(p[0]==' '&&p[2]==' '&&p[4]==' '&&
           p[1]>='0'&&p[1]<='2'&&p[3]>='1'&&p[3]<='8'&&p[5]>='0'&&p[5]<='3')
            result=(K386Profile){1,p[1]-'0',p[3]-'0',p[5]-'0'};
    }
    return result;
}
#endif
