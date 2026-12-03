#include "water_settings.h"
#include "water_control_color.h"
#include "water_physics.h"
#include "water_text_defaults.h"
#include "weather_service.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { SCREEN=480, GLYPH_W=24, GLYPH_H=28, BITMAP_BYTES=168, GLYPH_BYTES=169,
       CELSIUS_GLYPH=95+51+11172, GLYPHS=CELSIUS_GLYPH+1, NO_FIELD=-1, WAVE, VISCOSITY, PARTICLES, MESSAGE_1,
       REGION=MESSAGE_1+WATER_BODIES };
static const uint8_t *glyphs;
#ifdef ESP_PLATFORM
extern const uint8_t atlas_start[] asm("_binary_water_glyphs_bin_start");
#else
static uint8_t *host_atlas;
#endif

bool water_settings_init(WaterSettings *s)
{
#ifdef ESP_PLATFORM
    glyphs=atlas_start;
#else
    FILE *f=fopen(WATER_GLYPH_PATH,"rb");
    if(!f)return false;
    host_atlas=malloc(GLYPHS*GLYPH_BYTES);
    const bool ok=host_atlas&&fread(host_atlas,1,GLYPHS*GLYPH_BYTES,f)==GLYPHS*GLYPH_BYTES;
    fclose(f);
    if(!ok){free(host_atlas);host_atlas=NULL;return false;}
    glyphs=host_atlas;
#endif
    memset(s,0,sizeof(*s));
    s->field=NO_FIELD;
    s->initial=s->vowel=-1;
    s->wave=WATER_WAVE_DEFAULT;
    s->viscosity=WATER_VISCOSITY_DEFAULT;
    s->particles=WATER_PARTICLES_DEFAULT;
    for(int i=0;i<WATER_BODIES;++i)snprintf(s->messages[i],sizeof s->messages[i],"%s",water_text_defaults[i]);
    return true;
}

void water_settings_close_font(void)
{
#ifndef ESP_PLATFORM
    free(host_atlas);
    host_atlas=NULL;
#endif
    glyphs=NULL;
}

void water_settings_begin_map_search(WaterSettings *s)
{
    s->open=s->dirty=s->weather_page=s->map_search=true;
    s->map_page=false;s->field=REGION;
    s->input[0]=0;s->keyboard=2;
    s->initial=s->vowel=-1;s->final=0;s->error=NULL;
}

static unsigned next_cp(const char **p)
{
    const unsigned char *s=(const unsigned char *)*p;
    unsigned cp=*s++;
    if(cp>=0xe0&&cp<=0xef&&s[0]&&s[1]){
        cp=((cp&15)<<12)|((s[0]&63)<<6)|(s[1]&63);
        s+=2;
    }
    *p=(const char *)s;
    return cp;
}

static const uint8_t *glyph(unsigned cp)
{
    unsigned index='?'-32;
    if(cp>=32&&cp<127)index=cp-32;
    if(cp>=0x3131&&cp<=0x3163)index=95+cp-0x3131;
    if(cp>=0xac00&&cp<=0xd7a3)index=146+cp-0xac00;
    if(cp==0x2103)index=CELSIUS_GLYPH;
    return glyphs+index*GLYPH_BYTES;
}

static int text_width(const char *s)
{
    int width=0;
    while(*s)width+=glyph(next_cp(&s))[BITMAP_BYTES];
    return width;
}

static unsigned shade(const uint8_t *g,int x,int y)
{
    const int offset=y*GLYPH_W+x;
    return (g[offset/4]>>(2*(offset%4)))&3;
}

void water_text_rasterize(const char *text,WaterText *out)
{
    const int width=text_width(text)+2;
    out->width=width<WATER_TEXT_WIDTH?width:WATER_TEXT_WIDTH;
    memset(out->alpha,0,sizeof out->alpha);
    int cursor=0;
    while(*text){
        const uint8_t *g=glyph(next_cp(&text));
        const int end=cursor+g[BITMAP_BYTES];
        const int x0=(cursor*out->width+width-1)/width,x1=(end*out->width+width-1)/width;
        for(int y=0;y<GLYPH_H;++y)for(int x=x0;x<x1;++x)
            out->alpha[y*out->width+x]=(uint8_t)(85*shade(g,x*width/out->width-cursor,y));
        cursor=end;
    }
    water_physics_build_text_contact(out->alpha,out->width,WATER_TEXT_HEIGHT,out->contact);
}

static const char *const labels[]={"파도 강도","점성","물 입자 수","첫 번째 문장","두 번째 문장","세 번째 문장"};
static const char *const default_error="입력 범위를 확인하세요";
static const unsigned initial_keys[]={0x3131,0x3132,0x3134,0x3137,0x3138,0x3139,0x3141,0x3142,0x3143,0x3145,
    0x3146,0x3147,0x3148,0x3149,0x314a,0x314b,0x314c,0x314d,0x314e};
static const unsigned final_keys[]={0,0x3131,0x3132,0x3133,0x3134,0x3135,0x3136,0x3137,0x3139,0x313a,
    0x313b,0x313c,0x313d,0x313e,0x313f,0x3140,0x3141,0x3142,0x3144,0x3145,0x3146,
    0x3147,0x3148,0x314a,0x314b,0x314c,0x314d,0x314e};
static const unsigned korean[]={0x3142,0x3148,0x3137,0x3131,0x3145,0x315b,0x3155,0x3151,0x3150,0x3154,
    0x3141,0x3134,0x3147,0x3139,0x314e,0x3157,0x3153,0x314f,0x3163,
    0x314b,0x314c,0x314a,0x314d,0x3160,0x315c,0x3161,0x3132,0x3138,0x3143,0x3146,0x3149,0x3152,0x3156,0x3158,0x315a,0x315d,0x315f,0x3162,0x3159,0x315e};

static void append_cp(char *text,unsigned cp)
{
    const size_t n=strlen(text);
    const int bytes=cp<128?1:3;
    if(n+bytes>=WATER_MESSAGE_BYTES)return;
    if(bytes==1)text[n]=(char)cp;
    else{
        text[n]=(char)(0xe0|(cp>>12));
        text[n+1]=(char)(0x80|((cp>>6)&63));
        text[n+2]=(char)(0x80|(cp&63));
    }
    text[n+bytes]=0;
}

static unsigned pending_cp(const WaterSettings *s)
{
    if(s->initial>=0&&s->vowel>=0)return 0xac00+(s->initial*21+s->vowel)*28+s->final;
    if(s->initial>=0)return initial_keys[s->initial];
    return s->vowel>=0?0x314f+s->vowel:0;
}

static void commit_syllable(WaterSettings *s)
{
    const unsigned cp=pending_cp(s);
    if(cp)append_cp(s->input,cp);
    s->initial=s->vowel=-1;
    s->final=0;
}

static int index_of(unsigned cp,const unsigned *keys,int count)
{
    for(int i=0;i<count;++i)if(keys[i]==cp)return i;
    return -1;
}

/* Index of the leading and trailing consonants in a compound final. */
static const struct {int joined,first,second;} compounds[]={
    {3,1,19},{5,4,22},{6,4,27},{9,8,1},{10,8,16},{11,8,17},
    {12,8,19},{13,8,25},{14,8,26},{15,8,27},{18,17,19}
};

static void key_input(WaterSettings *s,unsigned cp)
{
    if(cp<128){commit_syllable(s);append_cp(s->input,cp);return;}
    if(cp>=0x314f){
        const int vowel=cp-0x314f;
        if(s->vowel<0){s->vowel=vowel;return;}
        if(s->final){
            int last=s->final;
            s->final=0;
            for(unsigned i=0;i<sizeof compounds/sizeof *compounds;++i){
                if(compounds[i].joined==last){
                    s->final=compounds[i].first;
                    last=compounds[i].second;
                    break;
                }
            }
            const int initial=index_of(final_keys[last],initial_keys,19);
            commit_syllable(s);
            s->initial=initial;
        }else commit_syllable(s);
        s->vowel=vowel;
        return;
    }
    const int initial=index_of(cp,initial_keys,19);
    const int final=index_of(cp,final_keys,28);
    if(s->initial>=0&&s->vowel>=0&&final>0){
        if(!s->final){s->final=final;return;}
        for(unsigned i=0;i<sizeof compounds/sizeof *compounds;++i){
            if(compounds[i].first==s->final&&compounds[i].second==final){
                s->final=compounds[i].joined;
                return;
            }
        }
    }
    commit_syllable(s);
    s->initial=initial;
}

static void delete_key(WaterSettings *s)
{
    if(s->final){
        for(unsigned i=0;i<sizeof compounds/sizeof *compounds;++i){
            if(compounds[i].joined==s->final){s->final=compounds[i].first;return;}
        }
        s->final=0;
        return;
    }
    if(s->vowel>=0){s->vowel=-1;return;}
    if(s->initial>=0){s->initial=-1;return;}
    size_t n=strlen(s->input);
    if(n)while(((unsigned char)s->input[--n]&0xc0)==0x80){}
    s->input[n]=0;
}

static void value_string(const WaterSettings *s,int field,char *buf)
{
    switch(field){
    case WAVE:snprintf(buf,WATER_MESSAGE_BYTES,"%ld",(long)s->wave);break;
    case VISCOSITY:snprintf(buf,WATER_MESSAGE_BYTES,"%.2g",(double)s->viscosity);break;
    case PARTICLES:snprintf(buf,WATER_MESSAGE_BYTES,"%d",s->particles);break;
    default:snprintf(buf,WATER_MESSAGE_BYTES,"%s",s->messages[field-MESSAGE_1]);break;
    }
}

static bool save_field(WaterSettings *s)
{
    commit_syllable(s);
    if(!s->input[0])return false;
    char *end;
    if(s->field==REGION){
        if(!(s->map_search?weather_service_search_places(s->input):weather_service_search(s->input)))return false;
    }else if(s->field>=MESSAGE_1){
        memcpy(s->messages[s->field-MESSAGE_1],s->input,sizeof s->input);
    }else if(s->field==VISCOSITY){
        const float value=strtof(s->input,&end);
        if(*end||!(value>=0&&value<=WATER_VISCOSITY_MAX))return false;
        s->viscosity=value;
    }else{
        const long long value=strtoll(s->input,&end,10);
        if(*end||value<0)return false;
        if(s->field==WAVE){
            if(value>WATER_WAVE_MAX)return false;
            s->wave=(int32_t)value;
        }
        else {
            if(value<WATER_PARTICLES_MIN||value>WATER_PARTICLES)return false;
            s->particles=(int)value;
        }
    }
    s->field=NO_FIELD;
    return true;
}

static unsigned keyboard_key(const WaterSettings *s,int i)
{
    static const char number[]="1234567890.";
    static const char lower[]="qwertyuiopasdfghjklzxcvbnm!?.,0123456789";
    static const char upper[]="QWERTYUIOPASDFGHJKLZXCVBNM!?.,0123456789";
    static const char symbols[]="!?.,:;\"'()[]{}<>+-=*/\\_@#$%&|~`^";
    if(s->field<MESSAGE_1)return i<(s->field==VISCOSITY?11:10)?number[i]:0;
    if(s->keyboard>=3)return i<(int)strlen(symbols)?symbols[i]:0;
    if(s->keyboard==2)return korean[i];
    const char *keys=s->keyboard==1?upper:lower;
    return i<(int)strlen(keys)?keys[i]:0;
}

bool water_settings_tap(WaterSettings *s,int x,int y)
{
    if((unsigned)x>=SCREEN||(unsigned)y>=SCREEN)return false;
    if(!s->open){
        if(!water_settings_gear_hit(x,y))return false;
        s->open=s->dirty=true;
        return false;
    }
    s->dirty=true;
    if(s->field==NO_FIELD){
        if(y<72&&x>=360){
            if(s->map_search){s->map_search=false;s->map_page=true;s->error=NULL;}
            else if(s->weather_page)s->weather_page=false;
            else s->open=false;
            return false;
        }
        if(s->weather_page){
            if(s->map_search){
                if(y>=135&&y<183&&x>=20&&x<460)water_settings_begin_map_search(s);
                else if(y>=259&&y<434&&x>=20&&x<460&&weather_service_select((y-259)/35)){
                    s->map_search=false;s->map_page=true;
                }
                return false;
            }
            if(y>=135&&y<183&&x>=240&&x<460){s->map_page=true;}
            else if(y>=135&&y<183&&x>=20&&x<230){
                s->field=REGION;s->input[0]=0;s->keyboard=2;
                s->initial=s->vowel=-1;s->final=0;s->error=NULL;
            }else if(y>=195&&y<240&&x>=20&&x<230)weather_service_refresh();
            else if(y>=259&&y<434&&x>=20&&x<460){
                weather_service_select((y-259)/35);
            }
            return false;
        }
        if(y<72&&x>=270&&x<355){water_settings_begin_map_search(s);return false;}
        if(y>=78&&y<78+(MESSAGE_1+WATER_BODIES)*64&&x>=20&&x<460){
            s->field=(y-78)/64;
            value_string(s,s->field,s->input);
            s->keyboard=0;
            s->initial=s->vowel=-1;
            s->final=0;
            s->error=NULL;
        }
        return false;
    }
    if(y<72&&x>=360){
        s->field=NO_FIELD;
        if(s->map_search){s->map_search=false;s->map_page=true;s->error=NULL;}
        return false;
    }
    s->error=NULL;
    if(y>=420&&y<466){
        if(x>=350){
            if(save_field(s))return true;
            s->error=default_error;
        }else if(x>=270)delete_key(s);
        else if(x>=180&&s->field>=MESSAGE_1)key_input(s,' ');
        else if(x>=110&&s->field>=MESSAGE_1){
            commit_syllable(s);
            /* Keep the selected language while visiting the symbols page. */
            s->keyboard+=s->keyboard>=3?-3:3;
        }
        else if(x>=10&&x<105&&s->field>=MESSAGE_1){commit_syllable(s);s->keyboard=(s->keyboard%3+1)%3;}
        return false;
    }
    if(x>=370&&y>=80&&y<132){
        s->input[0]=0;
        s->initial=s->vowel=-1;
        s->final=0;
    }else if(x>=15&&x<465&&y>=200&&y<408){
        const int i=(y-200)/52*10+(x-15)/45;
        const unsigned cp=keyboard_key(s,i);
        if(cp)key_input(s,cp);
    }
    return false;
}

static void rect(uint16_t *frame,int x,int y,int w,int h,uint16_t color)
{
    for(int row=y;row<y+h;++row)
        for(int col=x;col<x+w;++col)frame[row*SCREEN+col]=color;
}

static void label(uint16_t *frame,int x,int y,int box,const char *text,int size,uint16_t color,bool center)
{
    const int raw=text_width(text);
    if(!raw)return;
    const int scaled=raw*size/24;
    const int width=scaled<box?scaled:box;
    if(center)x+=(box-width)/2;
    int cursor=0;
    while(*text){
        const uint8_t *g=glyph(next_cp(&text));
        const int source_end=cursor+g[BITMAP_BYTES];
        const int start=(cursor*width+raw-1)/raw,end=(source_end*width+raw-1)/raw;
        for(int row=0;row<size;++row)for(int col=start;col<end;++col)
            if(shade(g,col*raw/width-cursor,row*GLYPH_H/size)>=2)frame[(y+row)*SCREEN+x+col]=color;
        cursor=source_end;
    }
}
void water_text_draw(uint16_t *frame,int x,int y,int box,const char *text,int size,uint16_t color)
{
    label(frame,x,y,box,text,size,color,false);
}
void water_text_draw_right(uint16_t *frame,int right,int y,int box,const char *text,int size,uint16_t color)
{
    const int scaled=text_width(text)*size/24;
    const int width=scaled<box?scaled:box;
    label(frame,right-width,y,box,text,size,color,false);
}
void water_text_draw_center(uint16_t *frame,int x,int y,int box,const char *text,int size,uint16_t color)
{
    label(frame,x,y,box,text,size,color,true);
}

static void button(uint16_t *frame,int x,int y,int w,int h,const char *text,uint16_t fill)
{
    rect(frame,x,y,w,h,fill);
    label(frame,x,y+(h-22)/2,w,text,22,0xffff,true);
}

enum { BUTTON_RADIUS=24, HIT_RADIUS=26 };

static bool bottom_button_hit(int x,int y,int center_x)
{
    if(x<center_x-HIT_RADIUS||x>center_x+HIT_RADIUS||
       y<WATER_ACTION_Y-HIT_RADIUS||y>WATER_ACTION_Y+HIT_RADIUS)return false;
    const int dx=x-center_x,dy=y-WATER_ACTION_Y;
    return dx*dx+dy*dy<=HIT_RADIUS*HIT_RADIUS;
}

bool water_settings_gear_hit(int x,int y){return bottom_button_hit(x,y,WATER_GEAR_X);}
bool water_reset_hit(int x,int y){return bottom_button_hit(x,y,WATER_RESET_X);}

static void control_base(uint16_t *frame,int cx,bool active)
{
    for(int y=-BUTTON_RADIUS;y<=BUTTON_RADIUS;++y)for(int x=-BUTTON_RADIUS;x<=BUTTON_RADIUS;++x){
        const int sq=x*x+y*y;
        if(sq>BUTTON_RADIUS*BUTTON_RADIUS)continue;
        uint16_t *dst=&frame[(WATER_ACTION_Y+y)*SCREEN+cx+x];
        const unsigned highlight=(unsigned)(BUTTON_RADIUS-y);
        const uint16_t fill=water_control_rgb(8,21+highlight/2,36+highlight);
        if(sq>=23*23){
            const uint16_t rim=active?water_control_rgb(72,177,206):water_control_rgb(56,123,151);
            *dst=water_control_blend(*dst,rim,y<0?208:156);
        }else{
            *dst=water_control_blend(*dst,fill,active?232:204);
        }
    }
}

static void reset_ripples(uint16_t *frame,float opacity)
{
    const float age=1-opacity;
    const float outer=24+13*age,inner=20+11*age;
    const float outer2=outer*outer,inner2=inner*inner;
    const int cy=WATER_ACTION_Y;
    for(int y=cy-38;y<SCREEN&&y<=cy+38;++y)for(int x=0;x<=WATER_RESET_X+38;++x){
        const int dx=x-WATER_RESET_X,dy=y-cy;
        const int sq=dx*dx+dy*dy;
        unsigned alpha=0;
        if(fabsf(sq-outer2)<outer*1.6f)alpha=(unsigned)(172*opacity);
        else if(inner>24&&fabsf(sq-inner2)<inner*1.3f)alpha=(unsigned)(95*opacity);
        if(alpha)frame[y*SCREEN+x]=water_control_blend(frame[y*SCREEN+x],water_control_rgb(132,222,240),alpha);
    }
}

void water_reset_icon(uint16_t *frame,bool active,float angle,float ripple)
{
    if(ripple>0)reset_ripples(frame,ripple);
    control_base(frame,WATER_RESET_X,active);
    const float cx=-sinf(angle),cy=-cosf(angle);
    for(int y=-23;y<=23;++y)for(int x=-23;x<=23;++x){
        const int sq=x*x+y*y;
        const bool arc=sq>=10*10&&sq<=13*13&&!(x>5&&y<0);
        const bool arrow=x>=5&&x<=15&&y>=-10&&y<=-3&&y+10>=abs(x-10);
        uint16_t *dst=&frame[(WATER_ACTION_Y+y)*SCREEN+WATER_RESET_X+x];
        if(arc||arrow)*dst=water_control_rgb(222,248,252);
        else if(active&&sq>=19*19&&sq<=22*22){
            const float ahead=x*cx+y*cy;
            if(ahead>5)*dst=water_control_rgb(69,185,220);
            if(ahead>17)*dst=water_control_rgb(174,240,252);
        }
    }
}

void water_settings_gear(uint16_t *frame,float turn)
{
    const int cx=WATER_GEAR_X,cy=WATER_ACTION_Y;
    control_base(frame,cx,turn>0);
    const float angle=turn*(2-turn)*0.98f;
    const float cs=cosf(angle),sn=sinf(angle);
    for(int y=-17;y<=17;++y)for(int x=-17;x<=17;++x){
        const int sq=x*x+y*y;
        if(sq>17*17||sq<6*6)continue;
        const float ax=fabsf(x*cs+y*sn),ay=fabsf(y*cs-x*sn);
        const bool tooth=ax<=3.0f||ay<=3.0f||(fabsf(ax-ay)<=3.4f&&sq<=16*16);
        const bool gear=sq>=6*6&&(sq<=13*13||tooth);
        if(gear)frame[(cy+y)*SCREEN+cx+x]=y<=0?water_control_rgb(229,249,252):water_control_rgb(165,223,235);
    }
}

void water_settings_render(const WaterSettings *s,uint16_t *frame)
{
    rect(frame,0,0,SCREEN,SCREEN,0x0863);
    if(s->field==NO_FIELD){
        if(s->weather_page){
            static WeatherServiceState weather;weather_service_get(&weather);
            if(s->map_search){
                label(frame,170,23,185,"지도 검색",28,0xffff,false);
                button(frame,365,16,93,45,"뒤로",0x2249);
                label(frame,24,79,430,s->input,25,0xffff,false);
                label(frame,24,109,430,"검색 결과를 선택하면 지도로 이동합니다",17,0x9dfb,false);
                button(frame,20,135,440,48,"다시 검색",0x2249);
                label(frame,24,210,430,weather.search_status,19,0x9dfb,false);
                for(int i=0;i<weather.candidate_count;++i){
                    char name[200];snprintf(name,sizeof name,"%s  %s",weather.candidates[i].name,weather.candidates[i].area);
                    button(frame,20,259+i*35,440,31,name,0x2249);
                }
                label(frame,24,446,430,"OpenStreetMap / Photon",17,0x9dfb,false);
                return;
            }
            label(frame,190,23,165,"날씨",28,0xffff,false);
            button(frame,365,16,93,45,"뒤로",0x2249);
            label(frame,24,79,430,weather.weather.location.name,25,0xffff,false);
            label(frame,24,109,430,weather.status,17,0x9dfb,false);
            button(frame,20,135,210,48,"지역 검색",0x2249);
            button(frame,240,135,220,48,"지도 선택",0x2249);
            button(frame,20,195,210,44,"지금 갱신",0x2249);
            label(frame,240,205,215,"Open-Meteo",17,0x9dfb,false);
            for(int i=0;i<weather.candidate_count;++i){
                char name[200];snprintf(name,sizeof name,"%s  %s",weather.candidates[i].name,weather.candidates[i].area);
                button(frame,20,259+i*35,440,31,name,0x2249);
            }
            label(frame,24,446,430,weather.search_status,17,0x9dfb,false);
            return;
        }
        label(frame,190,23,75,"설정",28,0xffff,false);
        button(frame,270,16,85,45,"날씨",0x2249);
        button(frame,365,16,93,45,"닫기",0x2249);
        for(int i=0;i<MESSAGE_1+WATER_BODIES;++i){
            const int y=78+i*64;
            char value[WATER_MESSAGE_BYTES];
            value_string(s,i,value);
            rect(frame,20,y,440,56,0x1128);
            label(frame,34,y+5,392,labels[i],17,0x9dfb,false);
            label(frame,34,y+25,392,value,24,0xffff,false);
            label(frame,430,y+17,20,">",22,0x9dfb,false);
        }
        return;
    }
    label(frame,190,23,165,s->field==REGION?(s->map_search?"지도 검색":"지역 검색"):labels[s->field],23,0xffff,false);
    button(frame,365,16,93,45,"취소",0x2249);
    rect(frame,20,80,345,52,0x1128);
    char edit[WATER_MESSAGE_BYTES];
    memcpy(edit,s->input,sizeof edit);
    if(pending_cp(s))append_cp(edit,pending_cp(s));
    label(frame,29,94,325,edit[0]?edit:"_",25,0xffff,false);
    button(frame,371,80,87,52,"지우기",0x2249);
    char wave_hint[32];
    snprintf(wave_hint,sizeof wave_hint,"0~%d 정수",WATER_WAVE_MAX);
    const char *hint=s->field==PARTICLES?"640~1200 정수":s->field==VISCOSITY?"0~10 사이 숫자":
        s->field==WAVE?wave_hint:s->field==REGION?(s->map_search?"도시명 또는 지명 입력 후 적용":"국내 도시명 입력 후 적용 / 동탄 지원"):"한글 / 영문 / 숫자 / 기호";
    label(frame,22,145,435,s->error?s->error:hint,19,s->error?0xfbe0:0x9dfb,false);
    for(int i=0;i<40;++i){
        const unsigned cp=keyboard_key(s,i);
        if(!cp)continue;
        char text[WATER_MESSAGE_BYTES]={0};
        append_cp(text,cp);
        button(frame,16+i%10*45,201+i/10*52,42,47,text,0x2249);
    }
    if(s->field>=MESSAGE_1){
        const int language=s->keyboard%3;
        const char *mode=language==2?"한글":language==1?"ABC":"abc";
        button(frame,14,421,90,44,mode,0x2249);
        button(frame,113,421,64,44,s->keyboard>=3?"문자":"기호",0x2249);
        button(frame,185,421,76,44,"공백",0x2249);
    }
    button(frame,272,421,70,44,"삭제",0x2249);
    button(frame,351,421,109,44,"적용",0x249f);
}
