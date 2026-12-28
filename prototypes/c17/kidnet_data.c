#define _POSIX_C_SOURCE 200809L
#define JSMN_STATIC
#define JSMN_PARENT_LINKS
#define JSMN_IMPLEMENTATION
#include "jsmn.h"
#include "kidnet_data.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define JSON_MAX_BYTES (4U * 1024U * 1024U)
#define JSON_MAX_PAIRS 128

typedef struct {
    char key[128];
    char value[2048];
} SettingPair;

typedef struct {
    char *source;
    jsmntok_t *tokens;
    int token_count;
} JsonDoc;

static void set_error(KnApp *app, const char *message)
{
    (void)snprintf(app->error, sizeof(app->error), "%s", message);
}

static void set_sql_error(KnApp *app, const char *operation)
{
    (void)snprintf(app->error, sizeof(app->error), "%s: %s", operation,
                   app->database ? sqlite3_errmsg(app->database) : "database is closed");
}

static bool ensure_directory(const char *path)
{
    char buffer[1200];
    size_t i;
    size_t length = strlen(path);

    if (length == 0 || length >= sizeof(buffer)) {
        return false;
    }
    memcpy(buffer, path, length + 1);
    for (i = 1; i <= length; i++) {
        if (buffer[i] == '/' || buffer[i] == '\0') {
            char saved = buffer[i];
            buffer[i] = '\0';
            if (mkdir(buffer, 0755) != 0 && errno != EEXIST) {
                return false;
            }
            buffer[i] = saved;
        }
    }
    return true;
}

static void utc_now(char output[32])
{
    time_t now = time(NULL);
    struct tm value;

    if (gmtime_r(&now, &value) == NULL ||
        strftime(output, 32, "%Y-%m-%dT%H:%M:%SZ", &value) == 0) {
        (void)snprintf(output, 32, "1970-01-01T00:00:00Z");
    }
}

static void utc_today(char output[11])
{
    time_t now = time(NULL);
    struct tm value;

    if (gmtime_r(&now, &value) == NULL ||
        strftime(output, 11, "%Y-%m-%d", &value) == 0) {
        (void)snprintf(output, 11, "1970-01-01");
    }
}

static bool json_doc_parse(KnApp *app, const char *path, JsonDoc *doc)
{
    FILE *stream;
    long length;
    size_t read_count;
    unsigned token_capacity;
    jsmn_parser parser;

    memset(doc, 0, sizeof(*doc));
    stream = fopen(path, "rb");
    if (stream == NULL) {
        (void)snprintf(app->error, sizeof(app->error), "Cannot open %s: %s",
                       path, strerror(errno));
        return false;
    }
    if (fseek(stream, 0, SEEK_END) != 0 || (length = ftell(stream)) < 0 ||
        (unsigned long)length > JSON_MAX_BYTES || fseek(stream, 0, SEEK_SET) != 0) {
        (void)snprintf(app->error, sizeof(app->error), "Invalid or oversized JSON file: %s",
                       path);
        fclose(stream);
        return false;
    }

    doc->source = malloc((size_t)length + 1);
    token_capacity = (unsigned)((size_t)length / 2 + 32);
    doc->tokens = calloc(token_capacity, sizeof(*doc->tokens));
    if (doc->source == NULL || doc->tokens == NULL) {
        set_error(app, "Not enough memory to read JSON content.");
        fclose(stream);
        free(doc->source);
        free(doc->tokens);
        memset(doc, 0, sizeof(*doc));
        return false;
    }
    read_count = fread(doc->source, 1, (size_t)length, stream);
    if (ferror(stream) || read_count != (size_t)length) {
        (void)snprintf(app->error, sizeof(app->error), "Cannot read %s", path);
        fclose(stream);
        free(doc->source);
        free(doc->tokens);
        memset(doc, 0, sizeof(*doc));
        return false;
    }
    fclose(stream);
    doc->source[read_count] = '\0';

    jsmn_init(&parser);
    doc->token_count = jsmn_parse(&parser, doc->source, read_count,
                                  doc->tokens, token_capacity);
    if (doc->token_count < 1 || doc->tokens[0].type != JSMN_OBJECT) {
        (void)snprintf(app->error, sizeof(app->error), "Malformed JSON object: %s", path);
        free(doc->source);
        free(doc->tokens);
        memset(doc, 0, sizeof(*doc));
        return false;
    }
    return true;
}

static void json_doc_free(JsonDoc *doc)
{
    free(doc->source);
    free(doc->tokens);
    memset(doc, 0, sizeof(*doc));
}

static int token_after(const JsonDoc *doc, int token_index)
{
    int end = doc->tokens[token_index].end;
    int next = token_index + 1;
    while (next < doc->token_count && doc->tokens[next].start < end) {
        next++;
    }
    return next;
}

static bool token_equals(const JsonDoc *doc, int token_index, const char *text)
{
    const jsmntok_t *token;
    size_t length;

    if (token_index < 0 || token_index >= doc->token_count) {
        return false;
    }
    token = &doc->tokens[token_index];
    length = strlen(text);
    return token->type == JSMN_STRING &&
           (size_t)(token->end - token->start) == length &&
           memcmp(doc->source + token->start, text, length) == 0;
}

static int object_get(const JsonDoc *doc, int object_index, const char *key)
{
    int current;
    int end;

    if (object_index < 0 || object_index >= doc->token_count ||
        doc->tokens[object_index].type != JSMN_OBJECT) {
        return -1;
    }
    current = object_index + 1;
    end = doc->tokens[object_index].end;
    while (current < doc->token_count && doc->tokens[current].start < end) {
        int value_index = current + 1;
        if (token_equals(doc, current, key)) {
            return value_index;
        }
        current = token_after(doc, value_index);
    }
    return -1;
}

static int array_at(const JsonDoc *doc, int array_index, size_t wanted)
{
    int current;
    int end;
    size_t index = 0;

    if (array_index < 0 || array_index >= doc->token_count ||
        doc->tokens[array_index].type != JSMN_ARRAY) {
        return -1;
    }
    current = array_index + 1;
    end = doc->tokens[array_index].end;
    while (current < doc->token_count && doc->tokens[current].start < end) {
        if (index == wanted) {
            return current;
        }
        current = token_after(doc, current);
        index++;
    }
    return -1;
}

static size_t array_count(const JsonDoc *doc, int array_index)
{
    int current;
    int end;
    size_t count = 0;

    if (array_index < 0 || array_index >= doc->token_count ||
        doc->tokens[array_index].type != JSMN_ARRAY) {
        return 0;
    }
    current = array_index + 1;
    end = doc->tokens[array_index].end;
    while (current < doc->token_count && doc->tokens[current].start < end) {
        current = token_after(doc, current);
        count++;
    }
    return count;
}

static bool token_copy(const JsonDoc *doc, int token_index, char *output,
                       size_t output_size)
{
    const jsmntok_t *token;
    size_t source_index;
    size_t out = 0;

    if (token_index < 0 || token_index >= doc->token_count ||
        doc->tokens[token_index].type != JSMN_STRING || output_size == 0) {
        return false;
    }
    token = &doc->tokens[token_index];
    for (source_index = (size_t)token->start;
         source_index < (size_t)token->end; source_index++) {
        unsigned char value = (unsigned char)doc->source[source_index];
        if (value == '\\') {
            unsigned char escape;
            if (++source_index >= (size_t)token->end) {
                return false;
            }
            escape = (unsigned char)doc->source[source_index];
            switch (escape) {
            case '"': value = '"'; break;
            case '\\': value = '\\'; break;
            case '/': value = '/'; break;
            case 'b': value = '\b'; break;
            case 'f': value = '\f'; break;
            case 'n': value = '\n'; break;
            case 'r': value = '\r'; break;
            case 't': value = '\t'; break;
            case 'u': {
                unsigned codepoint = 0;
                size_t digit;
                if (source_index + 4 >= (size_t)token->end) {
                    return false;
                }
                for (digit = 1; digit <= 4; digit++) {
                    unsigned char hex = (unsigned char)doc->source[source_index + digit];
                    codepoint <<= 4;
                    if (hex >= '0' && hex <= '9') codepoint += (unsigned)(hex - '0');
                    else if (hex >= 'a' && hex <= 'f') codepoint += (unsigned)(hex - 'a' + 10);
                    else if (hex >= 'A' && hex <= 'F') codepoint += (unsigned)(hex - 'A' + 10);
                    else return false;
                }
                source_index += 4;
                if (codepoint < 0x80) {
                    value = (unsigned char)codepoint;
                } else if (codepoint < 0x800) {
                    if (out + 2 >= output_size) return false;
                    output[out++] = (char)(0xC0 | (codepoint >> 6));
                    value = (unsigned char)(0x80 | (codepoint & 0x3F));
                } else {
                    if (out + 3 >= output_size) return false;
                    output[out++] = (char)(0xE0 | (codepoint >> 12));
                    output[out++] = (char)(0x80 | ((codepoint >> 6) & 0x3F));
                    value = (unsigned char)(0x80 | (codepoint & 0x3F));
                }
                break;
            }
            default:
                return false;
            }
        }
        if (out + 1 >= output_size) {
            return false;
        }
        output[out++] = (char)value;
    }
    output[out] = '\0';
    return true;
}

static bool object_string(const JsonDoc *doc, int object_index, const char *key,
                          char *output, size_t output_size)
{
    int value_index = object_get(doc, object_index, key);
    return value_index >= 0 &&
           token_copy(doc, value_index, output, output_size) &&
           output[0] != '\0';
}

static bool grade_valid(const char *grade_band)
{
    static const char *const grades[] = {
        "VPK", "Pre-K", "Kindergarten", "Grade 1", "Grade 2",
        "Grade 3", "Grade 4", "Grade 5", "Grades 6-8"
    };
    size_t i;
    for (i = 0; i < sizeof(grades) / sizeof(grades[0]); i++) {
        if (strcmp(grade_band, grades[i]) == 0) {
            return true;
        }
    }
    return false;
}

static bool valid_identifier(const char *identifier)
{
    size_t i;
    if (identifier[0] == '\0' ||
        !((identifier[0] >= 'A' && identifier[0] <= 'Z') ||
          (identifier[0] >= 'a' && identifier[0] <= 'z') ||
          (identifier[0] >= '0' && identifier[0] <= '9'))) {
        return false;
    }
    for (i = 1; identifier[i] != '\0'; i++) {
        char ch = identifier[i];
        if (!((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
              (ch >= '0' && ch <= '9') || ch == '_' || ch == '-')) {
            return false;
        }
    }
    return true;
}

static bool normalize_name(const char *input, char *output, size_t output_size)
{
    const unsigned char *start = (const unsigned char *)input;
    const unsigned char *end;
    size_t length;

    if (input == NULL) return false;
    while (*start != '\0' && isspace(*start)) start++;
    end = start + strlen((const char *)start);
    while (end > start && isspace(end[-1])) end--;
    length = (size_t)(end - start);
    if (length == 0 || length >= output_size) return false;
    memcpy(output, start, length);
    output[length] = '\0';
    return true;
}

static bool validate_question(const JsonDoc *doc, int question_index,
                              KnQuestion *question)
{
    size_t i;
    int answers_index;
    bool answer_found = false;

    memset(question, 0, sizeof(*question));
    if (!object_string(doc, question_index, "id", question->id, sizeof(question->id)) ||
        !valid_identifier(question->id) ||
        !object_string(doc, question_index, "prompt", question->prompt,
                       sizeof(question->prompt)) ||
        !object_string(doc, question_index, "correct_answer",
                       question->correct_answer, sizeof(question->correct_answer)) ||
        !object_string(doc, question_index, "explanation",
                       question->explanation, sizeof(question->explanation))) {
        return false;
    }
    answers_index = object_get(doc, question_index, "answers");
    question->answer_count = array_count(doc, answers_index);
    if (question->answer_count < 2 || question->answer_count > KN_MAX_ANSWERS) {
        return false;
    }
    for (i = 0; i < question->answer_count; i++) {
        int answer_index = array_at(doc, answers_index, i);
        if (!token_copy(doc, answer_index, question->answers[i],
                        sizeof(question->answers[i])) ||
            question->answers[i][0] == '\0') {
            return false;
        }
        if (strcmp(question->answers[i], question->correct_answer) == 0) {
            answer_found = true;
        }
    }
    return answer_found;
}

static int lesson_compare(const void *left, const void *right)
{
    const KnLesson *a = left;
    const KnLesson *b = right;
    int grade = strcmp(a->grade_band, b->grade_band);
    if (grade != 0) return grade;
    if (strcmp(a->subject, b->subject) != 0) {
        return strcmp(a->subject, b->subject);
    }
    return strcmp(a->title, b->title);
}

static bool load_template_index(KnApp *app, const char *filename)
{
    char path[1400];
    char expected_id[64];
    char schema_version[64];
    JsonDoc doc;
    int lessons_index;
    size_t lesson_total;
    size_t i;
    size_t stem_length;

    stem_length = strlen(filename) - 5;
    if (stem_length == 0 || stem_length >= sizeof(expected_id)) {
        (void)snprintf(app->error, sizeof(app->error), "Invalid template filename: %s",
                       filename);
        return false;
    }
    memcpy(expected_id, filename, stem_length);
    expected_id[stem_length] = '\0';
    if (!valid_identifier(expected_id) ||
        snprintf(path, sizeof(path), "%s/%s", app->content_dir, filename) >= (int)sizeof(path)) {
        set_error(app, "Content template path is invalid or too long.");
        return false;
    }
    if (!json_doc_parse(app, path, &doc)) {
        return false;
    }
    if (!object_string(&doc, 0, "template_id", schema_version, sizeof(schema_version)) ||
        strcmp(schema_version, expected_id) != 0) {
        (void)snprintf(app->error, sizeof(app->error),
                       "Template ID mismatch: file '%s', declared '%s'.",
                       expected_id, schema_version);
        json_doc_free(&doc);
        return false;
    }
    {
        int version_index = object_get(&doc, 0, "schema_version");
        if (version_index < 0 || doc.tokens[version_index].type != JSMN_PRIMITIVE ||
            doc.tokens[version_index].end - doc.tokens[version_index].start != 1 ||
            doc.source[doc.tokens[version_index].start] != '1') {
            set_error(app, "Unsupported lesson template schema version.");
            json_doc_free(&doc);
            return false;
        }
    }

    {
        char grade_band[32];
        char subject[64];
        int lessons_token;
        if (!object_string(&doc, 0, "grade_band", grade_band, sizeof(grade_band)) ||
            !grade_valid(grade_band) ||
            !object_string(&doc, 0, "subject", subject, sizeof(subject)) ||
            (lessons_token = object_get(&doc, 0, "lessons")) < 0 ||
            doc.tokens[lessons_token].type != JSMN_ARRAY ||
            (lesson_total = array_count(&doc, lessons_token)) == 0) {
            set_error(app, "Lesson template metadata is invalid.");
            json_doc_free(&doc);
            return false;
        }
        lessons_index = lessons_token;
        for (i = 0; i < lesson_total; i++) {
            int raw_lesson = array_at(&doc, lessons_index, i);
            int questions_index;
            KnLesson lesson;
            size_t previous;
            char difficulty_lower[16];
            size_t j;
            memset(&lesson, 0, sizeof(lesson));
            if (app->lesson_count >= KN_MAX_LESSONS ||
                !object_string(&doc, raw_lesson, "id", lesson.id, sizeof(lesson.id)) ||
                !valid_identifier(lesson.id) ||
                !object_string(&doc, raw_lesson, "title", lesson.title, sizeof(lesson.title)) ||
                !object_string(&doc, raw_lesson, "difficulty", difficulty_lower,
                               sizeof(difficulty_lower))) {
                set_error(app, "Lesson metadata is invalid or exceeds supported capacity.");
                json_doc_free(&doc);
                return false;
            }
            for (j = 0; difficulty_lower[j] != '\0'; j++) {
                char ch = difficulty_lower[j];
                lesson.difficulty[j] = (ch >= 'A' && ch <= 'Z')
                    ? (char)(ch - 'A' + 'a') : ch;
            }
            if (strcmp(lesson.difficulty, "easy") != 0 &&
                strcmp(lesson.difficulty, "medium") != 0 &&
                strcmp(lesson.difficulty, "hard") != 0) {
                set_error(app, "Lesson difficulty must be easy, medium, or hard.");
                json_doc_free(&doc);
                return false;
            }
            questions_index = object_get(&doc, raw_lesson, "questions");
            lesson.question_count = array_count(&doc, questions_index);
            if (lesson.question_count == 0 || lesson.question_count > KN_MAX_QUESTIONS) {
                set_error(app, "Lesson questions are empty or exceed supported capacity.");
                json_doc_free(&doc);
                return false;
            }
            for (previous = 0; previous < app->lesson_count; previous++) {
                if (strcmp(app->lessons[previous].id, lesson.id) == 0) {
                    set_error(app, "Lesson IDs must be unique across templates.");
                    json_doc_free(&doc);
                    return false;
                }
            }
            (void)snprintf(lesson.template_id, sizeof(lesson.template_id), "%s",
                           expected_id);
            (void)snprintf(lesson.grade_band, sizeof(lesson.grade_band), "%s",
                           grade_band);
            (void)snprintf(lesson.subject, sizeof(lesson.subject), "%s", subject);
            app->lessons[app->lesson_count++] = lesson;
        }
    }
    json_doc_free(&doc);
    return true;
}

static bool initialize_schema(KnApp *app)
{
    static const char schema[] =
        "PRAGMA foreign_keys = ON;"
        "CREATE TABLE IF NOT EXISTS profiles ("
        "id TEXT PRIMARY KEY, name TEXT NOT NULL, grade_band TEXT NOT NULL,"
        "preferences_json TEXT NOT NULL DEFAULT '{}', created_at TEXT NOT NULL,"
        "updated_at TEXT NOT NULL);"
        "CREATE TABLE IF NOT EXISTS profile_settings ("
        "profile_id TEXT NOT NULL REFERENCES profiles(id) ON DELETE CASCADE,"
        "key TEXT NOT NULL, value_json TEXT NOT NULL,"
        "PRIMARY KEY(profile_id,key));"
        "CREATE TABLE IF NOT EXISTS lesson_attempts ("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "profile_id TEXT NOT NULL REFERENCES profiles(id) ON DELETE CASCADE,"
        "lesson_id TEXT NOT NULL, score REAL NOT NULL, max_score REAL NOT NULL,"
        "completed INTEGER NOT NULL CHECK(completed IN (0,1)), attempted_at TEXT NOT NULL);"
        "CREATE INDEX IF NOT EXISTS lesson_attempts_profile_lesson "
        "ON lesson_attempts(profile_id,lesson_id,attempted_at);"
        "CREATE TABLE IF NOT EXISTS screen_time_policies ("
        "profile_id TEXT PRIMARY KEY REFERENCES profiles(id) ON DELETE CASCADE,"
        "enabled INTEGER NOT NULL CHECK(enabled IN (0,1)),"
        "daily_limit_minutes INTEGER CHECK(daily_limit_minutes IS NULL OR daily_limit_minutes>=0),"
        "updated_at TEXT NOT NULL);"
        "CREATE TABLE IF NOT EXISTS activity_events ("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "profile_id TEXT NOT NULL REFERENCES profiles(id) ON DELETE CASCADE,"
        "event_type TEXT NOT NULL, duration_seconds INTEGER NOT NULL CHECK(duration_seconds>=0),"
        "occurred_at TEXT NOT NULL);"
        "CREATE INDEX IF NOT EXISTS activity_events_profile_time "
        "ON activity_events(profile_id,occurred_at);";
    char *error_message = NULL;
    int result = sqlite3_exec(app->database, schema, NULL, NULL, &error_message);
    if (result != SQLITE_OK) {
        (void)snprintf(app->error, sizeof(app->error), "Cannot initialize SQLite: %s",
                       error_message ? error_message : sqlite3_errmsg(app->database));
        sqlite3_free(error_message);
        return false;
    }
    return true;
}

bool kn_app_open(KnApp *app, const char *data_dir, const char *content_dir)
{
    const char *home;
    const char *xdg;
    int result;

    memset(app, 0, sizeof(*app));
    if (data_dir != NULL && data_dir[0] != '\0') {
        (void)snprintf(app->data_dir, sizeof(app->data_dir), "%s", data_dir);
    } else {
        xdg = getenv("XDG_DATA_HOME");
        home = getenv("HOME");
        if (xdg != NULL && xdg[0] != '\0') {
            (void)snprintf(app->data_dir, sizeof(app->data_dir),
                           "%s/you-support-sotoa", xdg);
        } else if (home != NULL && home[0] != '\0') {
            (void)snprintf(app->data_dir, sizeof(app->data_dir),
                           "%s/.local/share/you-support-sotoa", home);
        } else {
            set_error(app, "Neither HOME nor XDG_DATA_HOME is set.");
            return false;
        }
    }
    if (snprintf(app->database_path, sizeof(app->database_path), "%s/data.sqlite3",
                 app->data_dir) >= (int)sizeof(app->database_path) ||
        snprintf(app->settings_path, sizeof(app->settings_path), "%s/settings.json",
                 app->data_dir) >= (int)sizeof(app->settings_path)) {
        set_error(app, "Data directory path is too long.");
        return false;
    }
    if (content_dir != NULL && content_dir[0] != '\0') {
        (void)snprintf(app->content_dir, sizeof(app->content_dir), "%s", content_dir);
    } else {
        (void)snprintf(app->content_dir, sizeof(app->content_dir), "content_samples");
    }
    if (!ensure_directory(app->data_dir)) {
        (void)snprintf(app->error, sizeof(app->error), "Cannot create data directory %s: %s",
                       app->data_dir, strerror(errno));
        return false;
    }
    result = sqlite3_open_v2(app->database_path, &app->database,
                             SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE |
                             SQLITE_OPEN_FULLMUTEX, NULL);
    if (result != SQLITE_OK) {
        set_sql_error(app, "Cannot open SQLite database");
        return false;
    }
    sqlite3_busy_timeout(app->database, 3000);
    if (!initialize_schema(app)) {
        return false;
    }
    return kn_load_catalog(app);
}

void kn_app_close(KnApp *app)
{
    if (app->database != NULL) {
        (void)sqlite3_close(app->database);
        app->database = NULL;
    }
}

bool kn_load_catalog(KnApp *app)
{
    DIR *directory = opendir(app->content_dir);
    struct dirent *entry;
    if (directory == NULL) {
        (void)snprintf(app->error, sizeof(app->error), "Cannot open content directory %s: %s",
                       app->content_dir, strerror(errno));
        return false;
    }
    app->lesson_count = 0;
    while ((entry = readdir(directory)) != NULL) {
        size_t length = strlen(entry->d_name);
        if (length > 5 && strcmp(entry->d_name + length - 5, ".json") == 0 &&
            strcmp(entry->d_name, "manifest.json") != 0 &&
            !load_template_index(app, entry->d_name)) {
            closedir(directory);
            return false;
        }
    }
    closedir(directory);
    if (app->lesson_count == 0) {
        set_error(app, "No lesson templates were found.");
        return false;
    }
    qsort(app->lessons, app->lesson_count, sizeof(app->lessons[0]), lesson_compare);
    return true;
}

bool kn_load_lesson(KnApp *app, const KnLesson *lesson, KnLessonContent *content)
{
    char path[1400];
    JsonDoc doc;
    int lessons_index;
    size_t lesson_total;
    size_t i;
    int matching_lesson = -1;

    if (snprintf(path, sizeof(path), "%s/%s.json", app->content_dir,
                 lesson->template_id) >= (int)sizeof(path)) {
        set_error(app, "Lesson template path is too long.");
        return false;
    }
    if (!json_doc_parse(app, path, &doc)) {
        return false;
    }
    lessons_index = object_get(&doc, 0, "lessons");
    lesson_total = array_count(&doc, lessons_index);
    for (i = 0; i < lesson_total; i++) {
        int candidate = array_at(&doc, lessons_index, i);
        char id[96];
        if (object_string(&doc, candidate, "id", id, sizeof(id)) &&
            strcmp(id, lesson->id) == 0) {
            matching_lesson = candidate;
            break;
        }
    }
    if (matching_lesson < 0) {
        set_error(app, "Lesson content is missing from its template.");
        json_doc_free(&doc);
        return false;
    }
    memset(content, 0, sizeof(*content));
    {
        int questions_index = object_get(&doc, matching_lesson, "questions");
        content->question_count = array_count(&doc, questions_index);
        if (content->question_count == 0 || content->question_count > KN_MAX_QUESTIONS) {
            set_error(app, "Lesson question count is invalid.");
            json_doc_free(&doc);
            return false;
        }
        for (i = 0; i < content->question_count; i++) {
            if (!validate_question(&doc, array_at(&doc, questions_index, i),
                                   &content->questions[i])) {
                set_error(app, "Lesson question is incomplete or invalid.");
                json_doc_free(&doc);
                return false;
            }
        }
    }
    json_doc_free(&doc);
    return true;
}

bool kn_list_profiles(KnApp *app, KnProfile *profiles, size_t capacity, size_t *count)
{
    sqlite3_stmt *statement = NULL;
    size_t used = 0;
    int result = sqlite3_prepare_v2(app->database,
        "SELECT id,name,grade_band FROM profiles ORDER BY name,id", -1,
        &statement, NULL);
    if (result != SQLITE_OK) {
        set_sql_error(app, "Cannot list profiles");
        return false;
    }
    while ((result = sqlite3_step(statement)) == SQLITE_ROW) {
        const unsigned char *id = sqlite3_column_text(statement, 0);
        const unsigned char *name = sqlite3_column_text(statement, 1);
        const unsigned char *grade = sqlite3_column_text(statement, 2);
        if (used >= capacity || id == NULL || name == NULL || grade == NULL) {
            set_error(app, "Too many profiles or invalid profile data.");
            sqlite3_finalize(statement);
            return false;
        }
        (void)snprintf(profiles[used].id, sizeof(profiles[used].id), "%s", id);
        (void)snprintf(profiles[used].name, sizeof(profiles[used].name), "%s", name);
        (void)snprintf(profiles[used].grade_band, sizeof(profiles[used].grade_band),
                       "%s", grade);
        used++;
    }
    sqlite3_finalize(statement);
    if (result != SQLITE_DONE) {
        set_sql_error(app, "Cannot read profiles");
        return false;
    }
    *count = used;
    return true;
}

bool kn_create_profile(KnApp *app, const char *name, const char *grade_band,
                       KnProfile *created)
{
    sqlite3_stmt *statement = NULL;
    char normalized_name[128];
    char timestamp[32];
    sqlite3_int64 rowid;
    int result;
    if (!normalize_name(name, normalized_name, sizeof(normalized_name)) ||
        !grade_valid(grade_band)) {
        set_error(app, "Enter a learner name and choose a supported grade band.");
        return false;
    }
    utc_now(timestamp);
    result = sqlite3_prepare_v2(app->database,
        "INSERT INTO profiles(id,name,grade_band,preferences_json,created_at,updated_at) "
        "VALUES(lower(hex(randomblob(16))),?,?, '{}',?,?)", -1, &statement, NULL);
    if (result != SQLITE_OK) {
        set_sql_error(app, "Cannot create profile");
        return false;
    }
    sqlite3_bind_text(statement, 1, normalized_name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(statement, 2, grade_band, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(statement, 3, timestamp, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(statement, 4, timestamp, -1, SQLITE_TRANSIENT);
    result = sqlite3_step(statement);
    sqlite3_finalize(statement);
    if (result != SQLITE_DONE) {
        set_sql_error(app, "Cannot save profile");
        return false;
    }
    rowid = sqlite3_last_insert_rowid(app->database);
    result = sqlite3_prepare_v2(app->database,
        "SELECT id FROM profiles WHERE rowid=?",
        -1, &statement, NULL);
    if (result != SQLITE_OK) {
        set_sql_error(app, "Cannot read created profile");
        return false;
    }
    sqlite3_bind_int64(statement, 1, rowid);
    result = sqlite3_step(statement);
    if (result == SQLITE_ROW && sqlite3_column_text(statement, 0) != NULL) {
        (void)snprintf(created->id, sizeof(created->id), "%s",
                       sqlite3_column_text(statement, 0));
        (void)snprintf(created->name, sizeof(created->name), "%s", normalized_name);
        (void)snprintf(created->grade_band, sizeof(created->grade_band), "%s",
                       grade_band);
        sqlite3_finalize(statement);
        return true;
    }
    sqlite3_finalize(statement);
    set_sql_error(app, "Cannot retrieve created profile");
    return false;
}

bool kn_update_profile(KnApp *app, const KnProfile *profile)
{
    sqlite3_stmt *statement = NULL;
    char normalized_name[128];
    char timestamp[32];
    int result;
    if (!normalize_name(profile->name, normalized_name, sizeof(normalized_name)) ||
        !grade_valid(profile->grade_band)) {
        set_error(app, "Profile name and grade band are required.");
        return false;
    }
    utc_now(timestamp);
    result = sqlite3_prepare_v2(app->database,
        "UPDATE profiles SET name=?,grade_band=?,updated_at=? WHERE id=?",
        -1, &statement, NULL);
    if (result != SQLITE_OK) {
        set_sql_error(app, "Cannot update profile");
        return false;
    }
    sqlite3_bind_text(statement, 1, normalized_name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(statement, 2, profile->grade_band, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(statement, 3, timestamp, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(statement, 4, profile->id, -1, SQLITE_TRANSIENT);
    result = sqlite3_step(statement);
    if (result != SQLITE_DONE || sqlite3_changes(app->database) == 0) {
        set_sql_error(app, "Cannot update profile");
        sqlite3_finalize(statement);
        return false;
    }
    sqlite3_finalize(statement);
    return true;
}

bool kn_delete_profile(KnApp *app, const char *profile_id)
{
    sqlite3_stmt *statement = NULL;
    int result = sqlite3_prepare_v2(app->database,
        "DELETE FROM profiles WHERE id=?", -1, &statement, NULL);
    if (result != SQLITE_OK) {
        set_sql_error(app, "Cannot delete profile");
        return false;
    }
    sqlite3_bind_text(statement, 1, profile_id, -1, SQLITE_TRANSIENT);
    result = sqlite3_step(statement);
    sqlite3_finalize(statement);
    if (result != SQLITE_DONE || sqlite3_changes(app->database) == 0) {
        set_error(app, "Profile no longer exists.");
        return false;
    }
    return true;
}

static bool profile_exists(KnApp *app, const char *profile_id)
{
    sqlite3_stmt *statement = NULL;
    int result = sqlite3_prepare_v2(app->database,
        "SELECT 1 FROM profiles WHERE id=?", -1, &statement, NULL);
    bool found = false;
    if (result != SQLITE_OK) {
        set_sql_error(app, "Cannot check profile");
        return false;
    }
    sqlite3_bind_text(statement, 1, profile_id, -1, SQLITE_TRANSIENT);
    found = sqlite3_step(statement) == SQLITE_ROW;
    sqlite3_finalize(statement);
    return found;
}

static bool read_settings(KnApp *app, SettingPair pairs[JSON_MAX_PAIRS], size_t *count)
{
    JsonDoc doc;
    size_t used = 0;
    size_t i;

    *count = 0;
    if (access(app->settings_path, F_OK) != 0) {
        return errno == ENOENT;
    }
    if (!json_doc_parse(app, app->settings_path, &doc)) {
        return false;
    }
    for (i = 1; i < (size_t)doc.token_count &&
                doc.tokens[i].start < doc.tokens[0].end;) {
        int value_index = (int)i + 1;
        int value_end;
        size_t key_length;
        size_t value_length;
        if (used >= JSON_MAX_PAIRS || doc.tokens[i].type != JSMN_STRING ||
            value_index >= doc.token_count) {
            set_error(app, "System settings contain too many or invalid entries.");
            json_doc_free(&doc);
            return false;
        }
        key_length = (size_t)(doc.tokens[i].end - doc.tokens[i].start);
        value_end = doc.tokens[value_index].end;
        if (doc.tokens[value_index].type == JSMN_STRING) {
            value_length = (size_t)(value_end - doc.tokens[value_index].start) + 2;
        } else {
            value_length = (size_t)(value_end - doc.tokens[value_index].start);
        }
        if (key_length == 0 || key_length >= sizeof(pairs[used].key) ||
            value_length >= sizeof(pairs[used].value) ||
            !token_copy(&doc, (int)i, pairs[used].key, sizeof(pairs[used].key))) {
            set_error(app, "A system setting is too large or invalid.");
            json_doc_free(&doc);
            return false;
        }
        if (doc.tokens[value_index].type == JSMN_STRING) {
            memcpy(pairs[used].value, doc.source + doc.tokens[value_index].start - 1,
                   value_length);
        } else {
            memcpy(pairs[used].value, doc.source + doc.tokens[value_index].start,
                   value_length);
        }
        pairs[used].value[value_length] = '\0';
        used++;
        i = (size_t)token_after(&doc, value_index);
    }
    json_doc_free(&doc);
    *count = used;
    return true;
}

bool kn_get_system_setting(KnApp *app, const char *key, char *value, size_t size)
{
    SettingPair pairs[JSON_MAX_PAIRS];
    size_t count;
    size_t i;
    if (!read_settings(app, pairs, &count)) {
        return false;
    }
    for (i = 0; i < count; i++) {
        if (strcmp(pairs[i].key, key) == 0) {
            if (strlen(pairs[i].value) >= size) {
                set_error(app, "System setting is too large.");
                return false;
            }
            (void)snprintf(value, size, "%s", pairs[i].value);
            return true;
        }
    }
    if (size > 0) value[0] = '\0';
    return true;
}

bool kn_set_system_setting(KnApp *app, const char *key, const char *json_value)
{
    SettingPair pairs[JSON_MAX_PAIRS];
    size_t count;
    size_t i;
    char temporary_path[1300];
    FILE *stream;
    bool replaced = false;
    jsmn_parser parser;
    jsmntok_t token;

    if (key == NULL || key[0] == '\0' || json_value == NULL ||
        strlen(key) >= sizeof(pairs[0].key) ||
        strlen(json_value) >= sizeof(pairs[0].value)) {
        set_error(app, "Setting key or value is empty or too large.");
        return false;
    }
    jsmn_init(&parser);
    {
        size_t value_length = strlen(json_value);
        int parsed = jsmn_parse(&parser, json_value, value_length, &token, 1);
        bool valid_string = parsed == 1 && token.type == JSMN_STRING &&
                            value_length >= 2 && json_value[0] == '"' &&
                            json_value[value_length - 1] == '"' &&
                            (size_t)token.end == value_length - 1;
        bool valid_non_string = parsed == 1 && token.type != JSMN_STRING &&
                                token.start == 0 &&
                                (size_t)token.end == value_length;
        if (!valid_string && !valid_non_string) {
            set_error(app, "System setting value is not a valid JSON value.");
            return false;
        }
    }
    if (!read_settings(app, pairs, &count)) {
        return false;
    }
    for (i = 0; i < count; i++) {
        if (strcmp(pairs[i].key, key) == 0) {
            (void)snprintf(pairs[i].value, sizeof(pairs[i].value), "%s", json_value);
            replaced = true;
            break;
        }
    }
    if (!replaced) {
        if (count >= JSON_MAX_PAIRS) {
            set_error(app, "System settings have reached their size limit.");
            return false;
        }
        (void)snprintf(pairs[count].key, sizeof(pairs[count].key), "%s", key);
        (void)snprintf(pairs[count].value, sizeof(pairs[count].value), "%s", json_value);
        count++;
    }
    if (snprintf(temporary_path, sizeof(temporary_path), "%s.tmp",
                 app->settings_path) >= (int)sizeof(temporary_path)) {
        set_error(app, "Settings path is too long.");
        return false;
    }
    stream = fopen(temporary_path, "w");
    if (stream == NULL) {
        (void)snprintf(app->error, sizeof(app->error), "Cannot write settings: %s",
                       strerror(errno));
        return false;
    }
    if (fputs("{\n", stream) == EOF) goto write_error;
    for (i = 0; i < count; i++) {
        if (fprintf(stream, "  \"%s\": %s%s\n", pairs[i].key, pairs[i].value,
                    i + 1 == count ? "" : ",") < 0) goto write_error;
    }
    if (fputs("}\n", stream) == EOF || fflush(stream) != 0) goto write_error;
    if (fclose(stream) != 0) {
        (void)remove(temporary_path);
        set_error(app, "Cannot close temporary settings file.");
        return false;
    }
    if (rename(temporary_path, app->settings_path) != 0) {
        (void)snprintf(app->error, sizeof(app->error), "Cannot replace settings file: %s",
                       strerror(errno));
        (void)remove(temporary_path);
        return false;
    }
    return true;

write_error:
    (void)fclose(stream);
    (void)remove(temporary_path);
    set_error(app, "Cannot write settings file.");
    return false;
}

bool kn_get_active_profile(KnApp *app, char profile_id[64])
{
    char value[128];
    JsonDoc doc;
    jsmn_parser parser;
    jsmntok_t tokens[4];
    int count;

    profile_id[0] = '\0';
    if (!kn_get_system_setting(app, "active_profile_id", value, sizeof(value))) {
        return false;
    }
    if (value[0] == '\0' || strcmp(value, "null") == 0) {
        return true;
    }
    jsmn_init(&parser);
    count = jsmn_parse(&parser, value, strlen(value), tokens, 4);
    if (count != 1 || tokens[0].type != JSMN_STRING ||
        strlen(value) >= sizeof(profile_id[0]) * 64) {
        set_error(app, "The active profile setting is invalid.");
        return false;
    }
    doc.source = value;
    doc.tokens = tokens;
    doc.token_count = count;
    if (!token_copy(&doc, 0, profile_id, 64)) {
        set_error(app, "The active profile setting is invalid.");
        return false;
    }
    if (profile_id[0] != '\0' && !profile_exists(app, profile_id)) {
        profile_id[0] = '\0';
    }
    return true;
}

bool kn_set_active_profile(KnApp *app, const char *profile_id)
{
    char value[160];
    if (profile_id != NULL && profile_id[0] != '\0') {
        if (!profile_exists(app, profile_id)) {
            set_error(app, "The selected learner profile no longer exists.");
            return false;
        }
        (void)snprintf(value, sizeof(value), "\"%s\"", profile_id);
    } else {
        (void)snprintf(value, sizeof(value), "null");
    }
    return kn_set_system_setting(app, "active_profile_id", value);
}

bool kn_completed_lessons(KnApp *app, const char *profile_id,
                          char ids[KN_MAX_LESSONS][96], size_t *count)
{
    sqlite3_stmt *statement = NULL;
    size_t used = 0;
    int result = sqlite3_prepare_v2(app->database,
        "SELECT DISTINCT lesson_id FROM lesson_attempts "
        "WHERE profile_id=? AND completed=1", -1, &statement, NULL);
    if (result != SQLITE_OK) {
        set_sql_error(app, "Cannot read completed lessons");
        return false;
    }
    sqlite3_bind_text(statement, 1, profile_id, -1, SQLITE_TRANSIENT);
    while ((result = sqlite3_step(statement)) == SQLITE_ROW) {
        const unsigned char *id = sqlite3_column_text(statement, 0);
        if (used >= KN_MAX_LESSONS || id == NULL) {
            sqlite3_finalize(statement);
            set_error(app, "Completed lesson list exceeds supported capacity.");
            return false;
        }
        (void)snprintf(ids[used++], 96, "%s", id);
    }
    sqlite3_finalize(statement);
    if (result != SQLITE_DONE) {
        set_sql_error(app, "Cannot read completed lessons");
        return false;
    }
    *count = used;
    return true;
}

bool kn_record_attempt(KnApp *app, const char *profile_id, const char *lesson_id,
                       unsigned score, unsigned max_score)
{
    sqlite3_stmt *statement = NULL;
    char timestamp[32];
    int result;
    if (max_score == 0 || score > max_score || !profile_exists(app, profile_id)) {
        set_error(app, "Attempt score or learner profile is invalid.");
        return false;
    }
    utc_now(timestamp);
    result = sqlite3_prepare_v2(app->database,
        "INSERT INTO lesson_attempts(profile_id,lesson_id,score,max_score,completed,attempted_at) "
        "VALUES(?,?,?,?,1,?)", -1, &statement, NULL);
    if (result != SQLITE_OK) {
        set_sql_error(app, "Cannot record lesson attempt");
        return false;
    }
    sqlite3_bind_text(statement, 1, profile_id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(statement, 2, lesson_id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(statement, 3, (int)score);
    sqlite3_bind_int(statement, 4, (int)max_score);
    sqlite3_bind_text(statement, 5, timestamp, -1, SQLITE_TRANSIENT);
    result = sqlite3_step(statement);
    sqlite3_finalize(statement);
    if (result != SQLITE_DONE) {
        set_sql_error(app, "Cannot save lesson attempt");
        return false;
    }
    return true;
}

bool kn_attempt_summary(KnApp *app, const char *profile_id, const char *lesson_id,
                        unsigned *attempt_count, unsigned *best_score,
                        unsigned *best_max_score)
{
    sqlite3_stmt *statement = NULL;
    int result = sqlite3_prepare_v2(app->database,
        "SELECT COUNT(*),COALESCE(MAX(score),0),"
        "COALESCE(MAX(max_score),0) FROM lesson_attempts "
        "WHERE profile_id=? AND lesson_id=? AND completed=1",
        -1, &statement, NULL);
    if (result != SQLITE_OK) {
        set_sql_error(app, "Cannot read attempt summary");
        return false;
    }
    sqlite3_bind_text(statement, 1, profile_id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(statement, 2, lesson_id, -1, SQLITE_TRANSIENT);
    result = sqlite3_step(statement);
    if (result != SQLITE_ROW) {
        sqlite3_finalize(statement);
        set_sql_error(app, "Cannot read attempt summary");
        return false;
    }
    *attempt_count = (unsigned)sqlite3_column_int(statement, 0);
    *best_score = (unsigned)sqlite3_column_int(statement, 1);
    *best_max_score = (unsigned)sqlite3_column_int(statement, 2);
    sqlite3_finalize(statement);
    return true;
}

bool kn_get_policy(KnApp *app, const char *profile_id, KnScreenTimePolicy *policy)
{
    sqlite3_stmt *statement = NULL;
    char today[11];
    int result = sqlite3_prepare_v2(app->database,
        "SELECT enabled,daily_limit_minutes FROM screen_time_policies WHERE profile_id=?",
        -1, &statement, NULL);
    if (result != SQLITE_OK) {
        set_sql_error(app, "Cannot read screen-time policy");
        return false;
    }
    sqlite3_bind_text(statement, 1, profile_id, -1, SQLITE_TRANSIENT);
    result = sqlite3_step(statement);
    memset(policy, 0, sizeof(*policy));
    if (result == SQLITE_ROW) {
        policy->enabled = sqlite3_column_int(statement, 0) != 0;
        policy->has_daily_limit = sqlite3_column_type(statement, 1) != SQLITE_NULL;
        if (policy->has_daily_limit) {
            policy->daily_limit_minutes = (unsigned)sqlite3_column_int(statement, 1);
        }
    } else if (result != SQLITE_DONE) {
        sqlite3_finalize(statement);
        set_sql_error(app, "Cannot read screen-time policy");
        return false;
    }
    sqlite3_finalize(statement);
    utc_today(today);
    result = sqlite3_prepare_v2(app->database,
        "SELECT COALESCE(SUM(duration_seconds),0) FROM activity_events "
        "WHERE profile_id=? AND substr(occurred_at,1,10)=?",
        -1, &statement, NULL);
    if (result != SQLITE_OK) {
        set_sql_error(app, "Cannot read screen-time usage");
        return false;
    }
    sqlite3_bind_text(statement, 1, profile_id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(statement, 2, today, -1, SQLITE_TRANSIENT);
    result = sqlite3_step(statement);
    if (result == SQLITE_ROW) {
        policy->used_today_seconds = (unsigned)sqlite3_column_int(statement, 0);
    }
    sqlite3_finalize(statement);
    return result == SQLITE_ROW;
}

bool kn_set_policy(KnApp *app, const char *profile_id,
                   const KnScreenTimePolicy *policy)
{
    sqlite3_stmt *statement = NULL;
    char timestamp[32];
    int result;
    if (!profile_exists(app, profile_id)) {
        set_error(app, "The selected learner profile no longer exists.");
        return false;
    }
    utc_now(timestamp);
    result = sqlite3_prepare_v2(app->database,
        "INSERT INTO screen_time_policies(profile_id,enabled,daily_limit_minutes,updated_at) "
        "VALUES(?,?,?,?) ON CONFLICT(profile_id) DO UPDATE SET "
        "enabled=excluded.enabled,daily_limit_minutes=excluded.daily_limit_minutes,"
        "updated_at=excluded.updated_at", -1, &statement, NULL);
    if (result != SQLITE_OK) {
        set_sql_error(app, "Cannot save screen-time policy");
        return false;
    }
    sqlite3_bind_text(statement, 1, profile_id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(statement, 2, policy->enabled ? 1 : 0);
    if (policy->enabled && policy->has_daily_limit) {
        sqlite3_bind_int(statement, 3, (int)policy->daily_limit_minutes);
    } else {
        sqlite3_bind_null(statement, 3);
    }
    sqlite3_bind_text(statement, 4, timestamp, -1, SQLITE_TRANSIENT);
    result = sqlite3_step(statement);
    sqlite3_finalize(statement);
    if (result != SQLITE_DONE) {
        set_sql_error(app, "Cannot save screen-time policy");
        return false;
    }
    return true;
}

bool kn_record_activity(KnApp *app, const char *profile_id, const char *event_type,
                        unsigned duration_seconds)
{
    static const char *const event_types[] = {
        "lesson_started", "lesson_completed", "game_started", "session_ended"
    };
    sqlite3_stmt *statement = NULL;
    char timestamp[32];
    size_t i;
    bool valid = false;
    int result;
    for (i = 0; i < sizeof(event_types) / sizeof(event_types[0]); i++) {
        if (strcmp(event_type, event_types[i]) == 0) valid = true;
    }
    if (!valid || !profile_exists(app, profile_id)) {
        set_error(app, "Activity type or learner profile is invalid.");
        return false;
    }
    utc_now(timestamp);
    result = sqlite3_prepare_v2(app->database,
        "INSERT INTO activity_events(profile_id,event_type,duration_seconds,occurred_at) "
        "VALUES(?,?,?,?)", -1, &statement, NULL);
    if (result != SQLITE_OK) {
        set_sql_error(app, "Cannot record activity");
        return false;
    }
    sqlite3_bind_text(statement, 1, profile_id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(statement, 2, event_type, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(statement, 3, (sqlite3_int64)duration_seconds);
    sqlite3_bind_text(statement, 4, timestamp, -1, SQLITE_TRANSIENT);
    result = sqlite3_step(statement);
    sqlite3_finalize(statement);
    if (result != SQLITE_DONE) {
        set_sql_error(app, "Cannot save activity");
        return false;
    }
    return true;
}

bool kn_list_activity(KnApp *app, const char *profile_id, KnActivityEvent *events,
                      size_t capacity, size_t *count)
{
    sqlite3_stmt *statement = NULL;
    size_t used = 0;
    int result = sqlite3_prepare_v2(app->database,
        "SELECT profile_id,event_type,duration_seconds,occurred_at "
        "FROM activity_events WHERE profile_id=? ORDER BY occurred_at DESC,id DESC LIMIT ?",
        -1, &statement, NULL);
    if (result != SQLITE_OK) {
        set_sql_error(app, "Cannot list activity");
        return false;
    }
    sqlite3_bind_text(statement, 1, profile_id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(statement, 2, (sqlite3_int64)capacity);
    while ((result = sqlite3_step(statement)) == SQLITE_ROW) {
        const unsigned char *profile = sqlite3_column_text(statement, 0);
        const unsigned char *type = sqlite3_column_text(statement, 1);
        const unsigned char *occurred = sqlite3_column_text(statement, 3);
        if (used >= capacity || profile == NULL || type == NULL || occurred == NULL) {
            sqlite3_finalize(statement);
            set_error(app, "Activity data exceeds supported capacity.");
            return false;
        }
        (void)snprintf(events[used].profile_id, sizeof(events[used].profile_id),
                       "%s", profile);
        (void)snprintf(events[used].event_type, sizeof(events[used].event_type),
                       "%s", type);
        events[used].duration_seconds = (unsigned)sqlite3_column_int(statement, 2);
        (void)snprintf(events[used].occurred_at, sizeof(events[used].occurred_at),
                       "%s", occurred);
        used++;
    }
    sqlite3_finalize(statement);
    if (result != SQLITE_DONE) {
        set_sql_error(app, "Cannot list activity");
        return false;
    }
    *count = used;
    return true;
}

bool kn_get_profile_setting(KnApp *app, const char *profile_id, const char *key,
                            char *json_value, size_t size)
{
    sqlite3_stmt *statement = NULL;
    int result = sqlite3_prepare_v2(app->database,
        "SELECT value_json FROM profile_settings WHERE profile_id=? AND key=?",
        -1, &statement, NULL);
    if (result != SQLITE_OK) {
        set_sql_error(app, "Cannot read profile setting");
        return false;
    }
    sqlite3_bind_text(statement, 1, profile_id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(statement, 2, key, -1, SQLITE_TRANSIENT);
    result = sqlite3_step(statement);
    if (result == SQLITE_DONE) {
        sqlite3_finalize(statement);
        if (size > 0) json_value[0] = '\0';
        return true;
    }
    if (result != SQLITE_ROW || sqlite3_column_text(statement, 0) == NULL ||
        strlen((const char *)sqlite3_column_text(statement, 0)) >= size) {
        sqlite3_finalize(statement);
        set_sql_error(app, "Cannot read profile setting");
        return false;
    }
    (void)snprintf(json_value, size, "%s", sqlite3_column_text(statement, 0));
    sqlite3_finalize(statement);
    return true;
}

bool kn_set_profile_setting(KnApp *app, const char *profile_id, const char *key,
                            const char *json_value)
{
    sqlite3_stmt *statement = NULL;
    jsmn_parser parser;
    jsmntok_t token;
    int result;
    if (key == NULL || key[0] == '\0' || json_value == NULL ||
        strlen(key) > 127 || strlen(json_value) > 2047) {
        set_error(app, "Profile setting key or value is invalid.");
        return false;
    }
    jsmn_init(&parser);
    if (jsmn_parse(&parser, json_value, strlen(json_value), &token, 1) != 1 ||
        token.start != 0 || (size_t)token.end != strlen(json_value)) {
        set_error(app, "Profile setting value is not valid JSON.");
        return false;
    }
    result = sqlite3_prepare_v2(app->database,
        "INSERT INTO profile_settings(profile_id,key,value_json) VALUES(?,?,?) "
        "ON CONFLICT(profile_id,key) DO UPDATE SET value_json=excluded.value_json",
        -1, &statement, NULL);
    if (result != SQLITE_OK) {
        set_sql_error(app, "Cannot save profile setting");
        return false;
    }
    sqlite3_bind_text(statement, 1, profile_id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(statement, 2, key, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(statement, 3, json_value, -1, SQLITE_TRANSIENT);
    result = sqlite3_step(statement);
    sqlite3_finalize(statement);
    if (result != SQLITE_DONE) {
        set_sql_error(app, "Cannot save profile setting");
        return false;
    }
    return true;
}
