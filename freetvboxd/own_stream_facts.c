#include <string.h>
#include "cjson/cJSON.h"
#include "own_stream_facts.h"

static const char *text_in(const cJSON *object, const char *name);
static const cJSON *item_in(const cJSON *object, const char *name);

int own_stream_facts_read(const char *json, struct own_stream_facts *out) {
  memset(out, 0, sizeof *out);
  out->kind = OWN_STREAM_KIND_UNKNOWN;
  cJSON *facts = cJSON_Parse(json);
  if (!cJSON_IsObject(facts)) {
    cJSON_Delete(facts);
    return -1;
  }
  const char *kind = text_in(facts, "kind");
  if (!strcmp(kind, "video")) out->kind = OWN_STREAM_TV;
  if (!strcmp(kind, "music")) out->kind = OWN_STREAM_RADIO;
  out->plays = cJSON_IsTrue(item_in(facts, "plays")) && out->kind != OWN_STREAM_KIND_UNKNOWN;
  if (!out->plays) {
    own_stream_fold_text(text_in(facts, "refusal"), out->refusal, sizeof out->refusal);
    const cJSON *refused = !strcmp(out->refusal, "audio_codec")
      ? cJSON_GetArrayItem(item_in(facts, "audio"), 0)
      : item_in(facts, "video");
    own_stream_fold_text(text_in(refused, "codec"), out->codec, sizeof out->codec);
  }
  own_stream_fold_text(text_in(facts, "station"), out->station, sizeof out->station);
  cJSON_Delete(facts);
  return 0;
}

static const char *text_in(const cJSON *object, const char *name) {
  const cJSON *item = item_in(object, name);
  return cJSON_IsString(item) ? item->valuestring : "";
}

static const cJSON *item_in(const cJSON *object, const char *name) {
  return cJSON_GetObjectItemCaseSensitive(object, name);
}
