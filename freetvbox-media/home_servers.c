#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "channel_io.h"
#include "fetch_client.h"
#include "home_servers.h"
#include "text_lines.h"
#include "web_address.h"
#include "xml_reader.h"

#define DOCUMENT_LIMIT (256 * 1024)
#define PAGE_LIMIT (4 * 1024 * 1024)
#define PAGE_ROWS 200
#define ROW_LIMIT 5000
#define ANSWER_LIMIT (3584 * 1024)
#define PAGES_LIMIT 200
#define ADDRESS_TEXT 1024
#define TITLE_TEXT 256
#define SERVICE "urn:schemas-upnp-org:service:ContentDirectory:"

struct server {
  char name[TITLE_TEXT];
  char id[128];
  char control[ADDRESS_TEXT];
};

struct row {
  char id[256];
  char title[TITLE_TEXT];
  char class[96];
  char date[32];
  char artist[TITLE_TEXT];
  char album[TITLE_TEXT];
  int children;
  char address[ADDRESS_TEXT];
  char type[64];
  char subtitles[ADDRESS_TEXT];
  long long bytes;
  int seconds;
  int width;
  int height;
  int folder;
};

static int read_server(int channel, const char *location, struct server *server);
static int read_page(int channel, const char *control, const char *object, int one_item, int start,
  char **didl, int *total, int *returned);
static int write_rows(const char *didl, const char *host, int already, size_t *bytes, FILE *out);
static void take_resource(struct xml_reader *reader, const char *host, struct row *row);
static void take_attribute_subtitles(const struct xml_reader *reader, const char *host,
  struct row *row);
static void take_caption(struct xml_reader *reader, const char *host, struct row *row);
static void take_subtitles(struct xml_reader *reader, const char *host, struct row *row);
static void keep_subtitles(const char *address, const char *host, struct row *row);
static int write_row(const struct row *row, int first, FILE *out);
static const char *kind_of(const struct row *row);
static int fits_class(const struct row *row, const char *type);
static int seconds_of(const char *text);
static char *fetch(int channel, const struct fetch_request *request, const void *data,
  size_t limit, size_t *size);
static size_t escape(const char *in, char *out, size_t size);

int home_servers_write(int channel, FILE *out) {
  const struct fetch_request search = {.action = FETCH_SEARCH};
  struct fetch_reply reply;
  static char found[FETCH_READ_LIMIT + 1];
  if (channel_write(channel, &search, sizeof search) ||
    channel_read(channel, &reply, sizeof reply)) return -1;
  if (reply.result < 0 || reply.result > FETCH_READ_LIMIT ||
    channel_read(channel, found, (size_t)reply.result)) return -1;
  found[reply.result] = 0;
  int count = 0;
  fprintf(out, "{\"servers\":[");
  char *rest = found;
  for (char *line = strsep(&rest, "\n"); line; line = strsep(&rest, "\n")) {
    static struct server server;
    if (!line[0] || read_server(channel, line, &server)) continue;
    char name[TITLE_TEXT * 2];
    char id[256];
    char control[ADDRESS_TEXT * 2];
    text_json(server.name, name, sizeof name);
    text_json(server.id, id, sizeof id);
    text_json(server.control, control, sizeof control);
    fprintf(out, "%s{\"name\":\"%s\",\"id\":\"%s\",\"control\":\"%s\"}", count++ ? "," : "", name,
      id, control);
  }
  fprintf(out, "]}\n");
  return fflush(out);
}

int home_server_browse(int channel, const char *control, const char *object, int one_item,
  FILE *out) {
  char host[64];
  if (web_address_host(control, host, sizeof host)) return -1;
  int rows = 0;
  int start = 0;
  int total = 0;
  int answered = 0;
  size_t bytes = 0;
  for (int page = 0; page < PAGES_LIMIT && rows < ROW_LIMIT && bytes < ANSWER_LIMIT; page++) {
    char *didl = NULL;
    int returned = 0;
    if (read_page(channel, control, object, one_item, start, &didl, &total, &returned)) break;
    if (!answered++) fprintf(out, "{\"entries\":[");
    rows += write_rows(didl, host, rows, &bytes, out);
    free(didl);
    start += returned;
    if (one_item || returned <= 0 || (total && start >= total)) break;
  }
  if (!answered) return -1;
  fprintf(out, "],\"more\":%s}\n", rows >= ROW_LIMIT || bytes >= ANSWER_LIMIT ? "true" : "false");
  return fflush(out);
}

static int read_server(int channel, const char *location, struct server *server) {
  memset(server, 0, sizeof *server);
  char host[64];
  size_t size = 0;
  if (web_address_host(location, host, sizeof host)) return -1;
  const struct fetch_request request = {.action = FETCH_OPEN_SAME_HOST,
    .size = (uint32_t)strlen(location)};
  char *document = fetch(channel, &request, location, DOCUMENT_LIMIT, &size);
  if (!document) return -1;
  struct xml_reader reader;
  xml_start(&reader, document, size);
  char field[XML_NAME_LIMIT] = "";
  char base[ADDRESS_TEXT];
  char next[ADDRESS_TEXT] = "";
  int wanted_service = 0;
  snprintf(base, sizeof base, "%s", location);
  for (enum xml_event event = xml_next(&reader); event != XML_FINISHED; event = xml_next(&reader)) {
    if (event == XML_OPEN) {
      snprintf(field, sizeof field, "%s", reader.name);
      if (!strcmp(field, "service")) wanted_service = 0;
      continue;
    }
    if (event == XML_CLOSE) {
      field[0] = 0;
      continue;
    }
    char text[ADDRESS_TEXT];
    xml_copy_text(&reader, text, sizeof text);
    text_drop_cut_letter(text, sizeof text);
    if (!strcmp(field, "friendlyName") && !server->name[0]) {
      text_utf8(text, server->name, sizeof server->name);
    } else if (!strcmp(field, "UDN") && !server->id[0]) {
      snprintf(server->id, sizeof server->id, "%.*s", (int)sizeof server->id - 1, text);
    } else if (!strcmp(field, "URLBase")) snprintf(base, sizeof base, "%s", text);
    else if (!strcmp(field, "serviceType")) {
      wanted_service = !strncmp(text, SERVICE, strlen(SERVICE));
    } else if (!strcmp(field, "controlURL") && wanted_service) {
      snprintf(next, sizeof next, "%s", text);
    }
  }
  free(document);
  char control_host[64];
  const int usable = server->name[0] && server->id[0] && next[0] &&
    !web_address_join(base, next, server->control, sizeof server->control) &&
    !web_address_host(server->control, control_host, sizeof control_host) &&
    !strcmp(control_host, host);
  return usable ? 0 : -1;
}

static int read_page(int channel, const char *control, const char *object, int one_item, int start,
  char **didl, int *total, int *returned) {
  char safe_object[1024];
  escape(object, safe_object, sizeof safe_object);
  char question[FETCH_QUESTION_LIMIT];
  const size_t address = strlen(control) + 1;
  static const char action[] = SERVICE "1#Browse";
  if (address + sizeof action >= sizeof question / 2) return -1;
  memcpy(question, control, address);
  memcpy(question + address, action, sizeof action);
  const size_t head = address + sizeof action;
  const int body = snprintf(question + head, sizeof question - head,
    "<?xml version=\"1.0\"?><s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
    "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body>"
    "<u:Browse xmlns:u=\"" SERVICE "1\"><ObjectID>%s</ObjectID><BrowseFlag>%s</BrowseFlag>"
    "<Filter>*</Filter><StartingIndex>%d</StartingIndex><RequestedCount>%d</RequestedCount>"
    "<SortCriteria></SortCriteria></u:Browse></s:Body></s:Envelope>", safe_object,
    one_item ? "BrowseMetadata" : "BrowseDirectChildren", start, one_item ? 1 : PAGE_ROWS);
  if (body < 0 || head + (size_t)body >= sizeof question) return -1;
  const struct fetch_request request = {.action = FETCH_ASK,
    .size = (uint32_t)(head + (size_t)body + 1)};
  size_t size = 0;
  char *answer = fetch(channel, &request, question, PAGE_LIMIT, &size);
  if (!answer) return -1;
  struct xml_reader reader;
  xml_start(&reader, answer, size);
  char field[XML_NAME_LIMIT] = "";
  size_t used = 0;
  *didl = calloc(1, size + 1);
  int result_seen = 0;
  int count_seen = 0;
  for (enum xml_event event = xml_next(&reader); *didl && event != XML_FINISHED;
    event = xml_next(&reader)) {
    if (event == XML_OPEN) {
      snprintf(field, sizeof field, "%s", reader.name);
      result_seen += !strcmp(field, "Result");
    } else if (event == XML_CLOSE) field[0] = 0;
    else if (!strcmp(field, "Result")) {
      used += xml_copy_text(&reader, *didl + used, size + 1 - used);
    } else if (!strcmp(field, "TotalMatches") || !strcmp(field, "NumberReturned")) {
      char number[16];
      xml_copy_text(&reader, number, sizeof number);
      *(field[0] == 'T' ? total : returned) = atoi(number);
      count_seen = 1;
    }
  }
  free(answer);
  if (result_seen && count_seen) return 0;
  free(*didl);
  *didl = NULL;
  return -1;
}

static int write_rows(const char *didl, const char *host, int already, size_t *bytes, FILE *out) {
  struct xml_reader reader;
  xml_start(&reader, didl, strlen(didl));
  static struct row row;
  char field[XML_NAME_LIMIT] = "";
  int inside = 0;
  int written = 0;
  for (enum xml_event event = xml_next(&reader); event != XML_FINISHED; event = xml_next(&reader)) {
    if (event == XML_OPEN) {
      const int folder = !strcmp(reader.name, "container");
      if (folder || !strcmp(reader.name, "item")) {
        memset(&row, 0, sizeof row);
        row.folder = folder;
        char children[16];
        row.children = xml_attribute(&reader, "childCount", children, sizeof children) ? -1
          : atoi(children);
        inside = !xml_attribute(&reader, "id", row.id, sizeof row.id);
      }
      snprintf(field, sizeof field, "%s", reader.name);
      if (inside && !strcmp(field, "res")) take_resource(&reader, host, &row);
      if (inside && (!strcmp(field, "CaptionInfoEx") || !strcmp(field, "CaptionInfo"))) {
        take_caption(&reader, host, &row);
      }
      continue;
    }
    if (event == XML_CLOSE) {
      const int ends = !strcmp(reader.name, "container") || !strcmp(reader.name, "item");
      if (ends && inside && row.title[0] && strcmp(kind_of(&row), "other") &&
        (row.folder || row.address[0]) && already + written < ROW_LIMIT &&
        *bytes < ANSWER_LIMIT) {
        *bytes += (size_t)write_row(&row, !(already + written), out);
        written++;
      }
      if (ends) inside = 0;
      field[0] = 0;
      continue;
    }
    if (!inside) continue;
    char text[TITLE_TEXT];
    xml_copy_text(&reader, text, sizeof text);
    text_drop_cut_letter(text, sizeof text);
    if (!strcmp(field, "title") && !row.title[0]) text_utf8(text, row.title, sizeof row.title);
    if (!strcmp(field, "artist")) text_utf8(text, row.artist, sizeof row.artist);
    if (!strcmp(field, "creator") && !row.artist[0]) {
      text_utf8(text, row.artist, sizeof row.artist);
    }
    if (!strcmp(field, "album")) text_utf8(text, row.album, sizeof row.album);
    if (!strcmp(field, "class")) snprintf(row.class, sizeof row.class, "%.95s", text);
    if (!strcmp(field, "date")) snprintf(row.date, sizeof row.date, "%.31s", text);
  }
  return written;
}

static void take_resource(struct xml_reader *reader, const char *host, struct row *row) {
  char protocol[256] = "";
  char number[32] = "";
  char length[32] = "";
  char picture[32] = "";
  take_attribute_subtitles(reader, host, row);
  xml_attribute(reader, "protocolInfo", protocol, sizeof protocol);
  if (strncmp(protocol, "http-get:", 9)) return;
  const char *type = strchr(protocol + 9, ':');
  type = type ? type + 1 : "";
  if (text_is_srt(type)) take_subtitles(reader, host, row);
  if (text_is_srt(type) || !strncasecmp(type, "text/", 5)) return;
  xml_attribute(reader, "size", number, sizeof number);
  const int better = fits_class(row, type) - fits_class(row, row->type);
  if (row->address[0] && (better < 0 || (!better && atoll(number) <= row->bytes))) return;
  xml_attribute(reader, "duration", length, sizeof length);
  xml_attribute(reader, "resolution", picture, sizeof picture);
  const int changed_by_server = strstr(protocol, "DLNA.ORG_CI=1") != NULL;
  if (changed_by_server && row->address[0]) return;
  if (reader->close_next || xml_next(reader) != XML_TEXT) return;
  char address[ADDRESS_TEXT];
  char address_host[64];
  xml_copy_text(reader, address, sizeof address);
  if (web_address_host(address, address_host, sizeof address_host) || strcmp(address_host, host)) {
    return;
  }
  snprintf(row->address, sizeof row->address, "%s", address);
  row->bytes = atoll(number);
  if (length[0]) row->seconds = seconds_of(length);
  sscanf(picture, "%dx%d", &row->width, &row->height);
  snprintf(row->type, sizeof row->type, "%.*s", (int)strcspn(type, ":;"), type);
}

static void take_attribute_subtitles(const struct xml_reader *reader, const char *host,
  struct row *row) {
  char type[64] = "srt";
  char address[ADDRESS_TEXT];
  xml_attribute(reader, "pv:subtitleFileType", type, sizeof type);
  if (!text_is_srt(type)) return;
  if (xml_attribute(reader, "pv:subtitleFileUri", address, sizeof address)) return;
  keep_subtitles(address, host, row);
}

static void take_caption(struct xml_reader *reader, const char *host, struct row *row) {
  char type[64] = "srt";
  xml_attribute(reader, "sec:type", type, sizeof type);
  if (text_is_srt(type)) take_subtitles(reader, host, row);
}

static void take_subtitles(struct xml_reader *reader, const char *host, struct row *row) {
  if (reader->close_next || xml_next(reader) != XML_TEXT) return;
  char address[ADDRESS_TEXT];
  xml_copy_text(reader, address, sizeof address);
  keep_subtitles(address, host, row);
}

static void keep_subtitles(const char *address, const char *host, struct row *row) {
  char address_host[64];
  if (row->subtitles[0] || strlen(address) + 1 >= sizeof row->subtitles) return;
  if (web_address_host(address, address_host, sizeof address_host)) return;
  if (!strcmp(address_host, host)) snprintf(row->subtitles, sizeof row->subtitles, "%s", address);
}

static int fits_class(const struct row *row, const char *type) {
  if (strstr(row->class, "videoItem")) return !strncasecmp(type, "video/", 6);
  if (strstr(row->class, "audioItem")) return !strncasecmp(type, "audio/", 6);
  if (strstr(row->class, "imageItem")) return !strncasecmp(type, "image/", 6);
  return 0;
}

static int write_row(const struct row *row, int first, FILE *out) {
  char id[sizeof row->id * 2];
  char title[sizeof row->title * 2];
  char address[sizeof row->address * 2];
  char date[sizeof row->date * 2];
  char artist[sizeof row->artist * 2];
  char album[sizeof row->album * 2];
  char subtitles[sizeof row->subtitles * 2];
  text_json(row->id, id, sizeof id);
  text_json(row->title, title, sizeof title);
  text_json(row->address, address, sizeof address);
  text_json(row->date, date, sizeof date);
  text_json(row->artist, artist, sizeof artist);
  text_json(row->album, album, sizeof album);
  text_json(strcmp(kind_of(row), "video") ? "" : row->subtitles, subtitles, sizeof subtitles);
  const int beside = subtitles[0] != 0;
  const int wrote = fprintf(out, "%s{\"id\":\"%s\",\"title\":\"%s\",\"kind\":\"%s\",\"bytes\":%lld,"
    "\"seconds\":%d,\"date\":\"%s\",\"address\":\"%s\",\"children\":%d,\"artist\":\"%s\",\"album\":\"%s\"%s%s%s}",
    first ? "" : ",", id, title, kind_of(row), row->bytes, row->seconds, date, address,
    row->children, artist, album, beside ? ",\"subtitles\":\"" : "", subtitles,
    beside ? "\"" : "");
  return wrote > 0 ? wrote : 0;
}

static const char *kind_of(const struct row *row) {
  if (row->folder) return "folder";
  if (strstr(row->class, "videoItem") || !strncmp(row->type, "video/", 6)) return "video";
  if (strstr(row->class, "audioItem") || !strncmp(row->type, "audio/", 6)) return "music";
  if (strstr(row->class, "imageItem") || !strncmp(row->type, "image/", 6)) return "photo";
  return "other";
}

static int seconds_of(const char *text) {
  int hours = 0;
  int minutes = 0;
  int seconds = 0;
  if (sscanf(text, "%d:%d:%d", &hours, &minutes, &seconds) != 3) return 0;
  return hours < 0 || hours > 1000 ? 0 : hours * 3600 + minutes * 60 + seconds;
}

static char *fetch(int channel, const struct fetch_request *request, const void *data,
  size_t limit, size_t *size) {
  int cut = 0;
  return fetch_whole(channel, request, data, limit, size, &cut);
}

static size_t escape(const char *in, char *out, size_t size) {
  size_t used = 0;
  for (; *in && used + 7 < size; in++) {
    const char *code = *in == '&' ? "&amp;" : *in == '<' ? "&lt;" : *in == '>' ? "&gt;"
      : *in == '"' ? "&quot;" : NULL;
    if (code) used += (size_t)snprintf(out + used, size - used, "%s", code);
    else out[used++] = *in;
  }
  out[used] = 0;
  return used;
}
