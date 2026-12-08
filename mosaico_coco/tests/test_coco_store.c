#include <string.h>
#include "../main/coco_store.c"
#define CHECK(x) do {if(!(x)){printf("FAIL line %d\n",__LINE__);return 1;}}while(0)
int main(void) {
 const coco_saved_t *s=coco_store_init();
 CHECK(s->scale==100 && s->volume==50 && !s->question[0]);
 CHECK(coco_store_voice_language()==COCO_VOICE_KO);
 CHECK(coco_store_set_voice_language(COCO_VOICE_AUTO));
 coco_store_preferences(150,0); CHECK(s->scale==150 && s->volume==0);
 coco_store_preferences(151,-1); CHECK(s->scale==150 && s->volume==0);
 coco_openai_reply_t reply={.question="first",.text="answer",.sources="https://source"};
 coco_store_reply(&reply); CHECK(!strcmp(s->question,"first"));
 coco_openai_reply_t failed={0}; coco_store_reply(&failed); CHECK(!strcmp(s->question,"first"));
 reply.question="second";reply.text="new answer";reply.sources=NULL;
 coco_store_reply(&reply); CHECK(!strcmp(s->question,"second") && !strcmp(s->answer,"new answer") && !s->sources[0]);
 int before=notifications;coco_store_reply(&reply);CHECK(before==notifications);
 save_once();
 free(saved);free(snapshot);s=coco_store_init();
 CHECK(coco_store_voice_language()==COCO_VOICE_AUTO);
 CHECK(s->scale==150 && s->volume==0 && !strcmp(s->question,"second") && !strcmp(s->answer,"new answer"));
 ((coco_saved_t *)disk)->version=1; ((coco_saved_t *)disk)->volume=50;
 free(saved);free(snapshot);s=coco_store_init();
 CHECK(s->version==3 && s->scale==100 && s->volume==50 && !strcmp(s->question,"second"));
 save_once();
 ((coco_saved_t *)disk)->volume=200;
 free(saved);free(snapshot);s=coco_store_init();CHECK(s->scale==100 && s->volume==50 && !s->question[0]);
 coco_openai_reply_t error_entry={.question="failed question",.text="Error: Responses HTTP 429 insufficient_quota"};
 coco_store_reply(&error_entry);save_once();
 free(saved);free(snapshot);s=coco_store_init();
 CHECK(!strcmp(s->question,"failed question") && strstr(s->answer,"429 insufficient_quota"));
 puts("Preferences bounds, latest pair, failed reply, deduplication and restart: PASS");return 0;
}
