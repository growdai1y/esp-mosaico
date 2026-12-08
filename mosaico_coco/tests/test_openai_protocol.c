#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "coco_openai_protocol.h"
int main(void) {
    coco_openai_reply_t owned = {0};
    owned.question = cJSON_malloc(6);
    strcpy(owned.question, "hello");
    coco_openai_reply_free(&owned);
    assert(owned.question == NULL);
    int16_t pcm[] = {0, 32767, -32768}; size_t bytes=0;
    unsigned char *body = coco_openai_transcription_body("gpt-transcribe", COCO_VOICE_AUTO, pcm, 3, &bytes);
    assert(body && bytes > 50);
    unsigned char *wav = (unsigned char *)strstr((char *)body, "RIFF");
    assert(wav && !memcmp(wav+8,"WAVEfmt ",8));
    assert(wav[24]==0xc0 && wav[25]==0x5d && wav[40]==6 && wav[49]==0x80);
    assert(!strstr((char *)body, "name=\"language"));
    cJSON_free(body);
    body = coco_openai_transcription_body("gpt-transcribe", COCO_VOICE_KO, pcm, 3, &bytes);
    assert(body && strstr((char *)body, "name=\"languages[]\"\r\n\r\nko\r\n"));
    cJSON_free(body);
    body = coco_openai_transcription_body("gpt-transcribe", COCO_VOICE_ENG, pcm, 3, &bytes);
    assert(body && strstr((char *)body, "name=\"languages[]\"\r\n\r\nen\r\n"));
    cJSON_free(body);
    body = coco_openai_transcription_body("gpt-4o-transcribe", COCO_VOICE_KO, pcm, 3, &bytes);
    assert(body && strstr((char *)body, "name=\"language\"\r\n\r\nko\r\n"));
    cJSON_free(body);
    assert(!coco_openai_transcription_body("x", COCO_VOICE_AUTO, NULL, 3, &bytes));
    char *request=coco_openai_build_response("gpt-5.4-mini", "quote \"test\"", NULL, "2026-12-07 23:00 Asia/Seoul", "Hwaseong, KR");
    cJSON *root=cJSON_Parse(request);
    assert(root && !cJSON_GetObjectItem(root,"modalities"));
    assert(cJSON_GetObjectItem(root,"input"));
    cJSON *tool=cJSON_GetArrayItem(cJSON_GetObjectItem(root,"tools"),0);
    assert(!strcmp(cJSON_GetObjectItem(tool,"type")->valuestring,"web_search"));
    cJSON_Delete(root);cJSON_free(request);
    coco_openai_reply_t reply={0};
    assert(coco_openai_parse_response("{\"status\":\"completed\",\"output\":[{\"type\":\"web_search_call\"},{\"type\":\"message\",\"content\":[{\"type\":\"output_text\",\"text\":\"Sunny\",\"annotations\":[{\"type\":\"url_citation\",\"title\":\"Weather\",\"url\":\"https://example.com/weather\"}]}]}]}",&reply));
    assert(!strcmp(reply.text,"Sunny") && strstr(reply.sources,"https://example.com/weather"));
    coco_openai_reply_free(&reply);
    assert(!coco_openai_parse_response("{\"status\":\"incomplete\",\"output\":[]}",&reply));
    assert(!coco_openai_parse_response("{\"error\":{\"message\":\"bad key\"}}",&reply));
    assert(!coco_openai_parse_response("{\"status\":\"completed\",\"output\":[{\"type\":\"message\",\"content\":[{\"type\":\"refusal\",\"refusal\":\"No\"}]}]}",&reply));
    request=coco_openai_speech_body("gpt-4o-mini-tts","hello");root=cJSON_Parse(request);
    if (strcmp(cJSON_GetObjectItem(root,"voice")->valuestring,"marin") ||
        !cJSON_IsString(cJSON_GetObjectItem(root,"instructions"))) { puts("FAIL: requested voice/style"); return 1; }
    assert(root && !strcmp(cJSON_GetObjectItem(root,"response_format")->valuestring,"pcm"));
    cJSON_Delete(root);cJSON_free(request);
    char error[256];
    coco_openai_format_error(error, sizeof(error), "Responses", 401, "ESP_FAIL");
    assert(strstr(error,"401") && strstr(error,"Responses") && strstr(error,"API"));
    coco_openai_format_error(error, sizeof(error), "Responses", 0, "ESP_ERR_TIMEOUT");
    assert(strstr(error,"ESP_ERR_TIMEOUT"));
    puts("STT WAV multipart, Responses web search, citations, errors and TTS: PASS");
}
