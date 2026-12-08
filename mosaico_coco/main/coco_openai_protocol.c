#include "coco_openai_protocol.h"
#include <stdio.h>
#include <string.h>

static void put32(unsigned char *out, uint32_t value)
{
    for (int i=0;i<4;++i) out[i]=(unsigned char)(value>>(i*8));
}

unsigned char *coco_openai_transcription_body(const char *model, coco_voice_language_t language, const int16_t *pcm,
                                            size_t count, size_t *bytes)
{
    if (!model || !*model || strpbrk(model,"\r\n\"") || !pcm || !count ||
        count>COCO_MAX_AUDIO_SAMPLES || !bytes ||
        (unsigned)language > COCO_VOICE_ENG) return NULL;
    char hint[128] = "";
    if (language != COCO_VOICE_AUTO) {
        bool multi_language = !strcmp(model, "gpt-transcribe") || !strncmp(model, "gpt-transcribe-", 15);
        snprintf(hint, sizeof(hint), "--" COCO_MULTIPART_BOUNDARY
                 "\r\nContent-Disposition: form-data; name=\"%s\"\r\n\r\n%s\r\n",
                 multi_language ? "languages[]" : "language", language == COCO_VOICE_KO ? "ko" : "en");
    }
    char prefix[512];
    int size=snprintf(prefix,sizeof(prefix),
        "--" COCO_MULTIPART_BOUNDARY "\r\nContent-Disposition: form-data; name=\"model\"\r\n\r\n%s\r\n"
        "%s--" COCO_MULTIPART_BOUNDARY "\r\nContent-Disposition: form-data; name=\"file\"; filename=\"recording.wav\"\r\n"
        "Content-Type: audio/wav\r\n\r\n",model,hint);
    const char suffix[]="\r\n--" COCO_MULTIPART_BOUNDARY "--\r\n";
    if(size<0 || (size_t)size>=sizeof(prefix)) return NULL;
    *bytes=(size_t)size+44+count*2+sizeof(suffix)-1;
    unsigned char *body=cJSON_malloc(*bytes+1);
    if(!body)return NULL;
    memcpy(body,prefix,size);
    unsigned char *wav=body+size;
    memset(wav,0,44);
    memcpy(wav,"RIFF",4);put32(wav+4,36+count*2);
    memcpy(wav+8,"WAVEfmt ",8);put32(wav+16,16);
    wav[20]=1;wav[22]=1;put32(wav+24,24000);put32(wav+28,48000);
    wav[32]=2;wav[34]=16;memcpy(wav+36,"data",4);put32(wav+40,count*2);
    for(size_t i=0;i<count;++i){wav[44+i*2]=(unsigned char)pcm[i];wav[45+i*2]=(unsigned char)((uint16_t)pcm[i]>>8);}
    memcpy(wav+44+count*2,suffix,sizeof(suffix));
    return body;
}

char *coco_openai_build_response(const char *model,const char *text,const cJSON *history,
                                const char *local_time,const char *location)
{
    if(!model || !text || !*text || strlen(text)>8192)return NULL;
    char instructions[1536];
    int n=snprintf(instructions,sizeof(instructions),
        "You are Coco, a friendly ESP-Mosaico assistant. Reply in the user's language in one or two concise sentences. "
        "For weather, stock quotes, news or other time-sensitive facts, use web_search; never invent live facts. "
        "Use the location explicitly named by the user, otherwise the default location below. "
        "If the search cannot establish a current value, say so. Do not confuse a forecast with an observation. "
        "Keep citations in the response. For date, clock time or day of week, convert the current reference time "
        "to the requested or default city's local time, including daylight saving time when applicable. "
        "For an ambiguous city, ask which region or country the user means. "
        "Current reference time: %s. Default location: %s.",
        local_time?local_time:"unknown",location?location:"unspecified; ask the user");
    if(n<0 || (size_t)n>=sizeof(instructions))return NULL;
    char *result=NULL;
    cJSON *root=cJSON_CreateObject(),*user=cJSON_CreateObject();
    cJSON *input=root?cJSON_AddArrayToObject(root,"input"):NULL;
    if(!root || !user || !input)goto done;
    if(!cJSON_AddStringToObject(root,"model",model) || !cJSON_AddBoolToObject(root,"store",false) ||
       !cJSON_AddNumberToObject(root,"max_output_tokens",2048) ||
       !cJSON_AddStringToObject(root,"instructions",instructions))goto done;
    cJSON *reasoning=cJSON_AddObjectToObject(root,"reasoning");
    if(!reasoning || !cJSON_AddStringToObject(reasoning,"effort","low"))goto done;
    const cJSON *item;
    cJSON_ArrayForEach(item,history){
        cJSON *copy=cJSON_Duplicate(item,true);
        if(!copy)goto done;
        if(!cJSON_AddItemToArray(input,copy)){cJSON_Delete(copy);goto done;}
    }
    if(!cJSON_AddStringToObject(user,"role","user") || !cJSON_AddStringToObject(user,"content",text))goto done;
    if(!cJSON_AddItemToArray(input,user))goto done;
    user=NULL;
    cJSON *tools=cJSON_AddArrayToObject(root,"tools"),*tool=cJSON_CreateObject();
    if(!tools || !tool){cJSON_Delete(tool);goto done;}
    if(!cJSON_AddItemToArray(tools,tool)){cJSON_Delete(tool);goto done;}
    if(!cJSON_AddStringToObject(tool,"type","web_search"))goto done;
    result=cJSON_PrintUnformatted(root);
done:
    cJSON_Delete(user);cJSON_Delete(root);return result;
}

static bool append(char *out,size_t capacity,const char *text)
{
    size_t used=strlen(out),n=strlen(text);
    if(n>=capacity-used)return false;
    memcpy(out+used,text,n+1);return true;
}

// Hosted search returns display citations separately as annotations.
static void strip_search_markers(char *text)
{
    char *read=text,*write=text;
    while(*read){
        if(!strncmp(read,"\xee\x88\x80",3)){
            char *end=strstr(read+3,"\xee\x88\x81");
            if(end){read=end+3;continue;}
        }
        *write++=*read++;
    }
    *write=0;
}

bool coco_openai_parse_response(const char *body,coco_openai_reply_t *out)
{
    if(!body || !out)return false;
    memset(out,0,sizeof(*out));
    cJSON *root=cJSON_Parse(body);
    cJSON *status=cJSON_GetObjectItemCaseSensitive(root,"status");
    bool ok=cJSON_IsString(status) && !strcmp(status->valuestring,"completed");
    if(!ok){cJSON_Delete(root);return false;}
    out->text=cJSON_malloc(8193);out->sources=cJSON_malloc(2049);
    if(!out->text || !out->sources)goto fail;
    out->text[0]=0;out->sources[0]=0;
    const cJSON *item,*part,*citation;
    int source_count=0;
    cJSON_ArrayForEach(item,cJSON_GetObjectItemCaseSensitive(root,"output")){
        cJSON *type=cJSON_GetObjectItemCaseSensitive(item,"type");
        if(!cJSON_IsString(type) || strcmp(type->valuestring,"message"))continue;
        cJSON_ArrayForEach(part,cJSON_GetObjectItemCaseSensitive(item,"content")){
            type=cJSON_GetObjectItemCaseSensitive(part,"type");
            cJSON *text=cJSON_GetObjectItemCaseSensitive(part,"text");
            if(!cJSON_IsString(type) || strcmp(type->valuestring,"output_text") || !cJSON_IsString(text))continue;
            if(out->text[0] && !append(out->text,8193,"\n"))goto fail;
            if(!append(out->text,8193,text->valuestring))goto fail;
            cJSON_ArrayForEach(citation,cJSON_GetObjectItemCaseSensitive(part,"annotations")){
                cJSON *url=cJSON_GetObjectItemCaseSensitive(citation,"url");
                cJSON *title=cJSON_GetObjectItemCaseSensitive(citation,"title");
                if(source_count>=3 || !cJSON_IsString(url) || strlen(url->valuestring)>512 ||
                    (strncmp(url->valuestring,"https://",8) && strncmp(url->valuestring,"http://",7)) ||
                    strstr(out->sources,url->valuestring))continue;
                char source[672];
                snprintf(source,sizeof(source),"%s%.128s\n%s\n",source_count?"\n":"",
                         cJSON_IsString(title)?title->valuestring:"Source",url->valuestring);
                if(append(out->sources,2049,source))++source_count;
            }
        }
    }
    cJSON_Delete(root);
    strip_search_markers(out->text);
    if(out->text[0])return true;
    coco_openai_reply_free(out);return false;
fail:
    cJSON_Delete(root);coco_openai_reply_free(out);return false;
}

char *coco_openai_speech_body(const char *model,const char *text)
{
    if(!model || !text || !*text)return NULL;
    cJSON *root=cJSON_CreateObject();char *result=NULL;
    if(root && cJSON_AddStringToObject(root,"model",model) &&
       cJSON_AddStringToObject(root,"voice","marin") &&
       cJSON_AddStringToObject(root,"instructions","Use a warm feminine voice, gently cheerful and natural, with calm conversational pacing. Keep the brightness restrained; do not sound exaggerated, theatrical, or overly excited. Speak clearly in the language of the text.") &&
       cJSON_AddStringToObject(root,"input",text) &&
       cJSON_AddStringToObject(root,"response_format","pcm"))result=cJSON_PrintUnformatted(root);
    cJSON_Delete(root);return result;
}

void coco_openai_format_error(char *out, size_t capacity, const char *stage, int http_status, const char *detail)
{
    const char *reason = http_status == 401 ? "API key authentication failed" :
        http_status == 403 ? "API access denied" :
        http_status == 429 ? "Check rate limits or API credit" :
        http_status >= 500 ? "OpenAI server error" :
        http_status ? "API request rejected" : "Connection or response processing failed";
    snprintf(out, capacity, "%s: %s (HTTP %d, %s)", stage, reason, http_status, detail ? detail : "");
}
void coco_openai_reply_free(coco_openai_reply_t *reply)
{
    if(!reply)return;
    cJSON_free(reply->question);cJSON_free(reply->text);cJSON_free(reply->sources);cJSON_free(reply->pcm);
    memset(reply,0,sizeof(*reply));
}
