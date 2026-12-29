/* File, time and log helpers behind include/SDL3/SDL.h (Wii build). */
#include <SDL3/SDL.h>
#include <dirent.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

uint64_t Psyz_OsNowUs(void);

size_t SDL_strlcpy(char *dst, const char *src, size_t size) {
    size_t length = strlen(src);
    if (size) {
        size_t count = length < size - 1 ? length : size - 1;
        memcpy(dst, src, count);
        dst[count] = 0;
    }
    return length;
}

void SDL_Log(const char *format, ...) {
    va_list args;
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    fputc('\n', stderr);
}

const char *SDL_GetError(void) { return strerror(errno); }

bool SDL_GetCurrentTime(SDL_Time *ticks) {
    time_t now = time(NULL);
    if (now == (time_t)-1) return false;
    *ticks = (SDL_Time)now * SDL_NS_PER_SECOND;
    return true;
}

bool SDL_TimeToDateTime(SDL_Time ticks, SDL_DateTime *date, bool local) {
    time_t seconds = (time_t)(ticks / SDL_NS_PER_SECOND);
    struct tm parts;
    if (!(local ? localtime_r(&seconds, &parts) : gmtime_r(&seconds, &parts))) return false;
    memset(date, 0, sizeof(*date));
    date->year = parts.tm_year + 1900;
    date->month = parts.tm_mon + 1;
    date->day = parts.tm_mday;
    date->hour = parts.tm_hour;
    date->minute = parts.tm_min;
    date->second = parts.tm_sec;
    date->nanosecond = (int)(ticks % SDL_NS_PER_SECOND);
    date->day_of_week = parts.tm_wday;
    return true;
}

/* The console clock has no time zone, so local time and UTC are the same here. */
bool SDL_DateTimeToTime(const SDL_DateTime *date, SDL_Time *ticks) {
    struct tm parts = {0};
    parts.tm_year = date->year - 1900;
    parts.tm_mon = date->month - 1;
    parts.tm_mday = date->day;
    parts.tm_hour = date->hour;
    parts.tm_min = date->minute;
    parts.tm_sec = date->second;
    time_t seconds = mktime(&parts);
    if (seconds == (time_t)-1) return false;
    *ticks = ((SDL_Time)seconds - date->utc_offset) * SDL_NS_PER_SECOND + date->nanosecond;
    return true;
}

Uint64 SDL_GetTicksNS(void) { return Psyz_OsNowUs() * 1000; }

bool SDL_GetPathInfo(const char *path, SDL_PathInfo *info) {
    struct stat st;
    if (stat(path, &st) != 0) {
        if (info) memset(info, 0, sizeof(*info));
        return false;
    }
    if (info) {
        info->type = S_ISREG(st.st_mode) ? SDL_PATHTYPE_FILE :
                     S_ISDIR(st.st_mode) ? SDL_PATHTYPE_DIRECTORY : SDL_PATHTYPE_OTHER;
        info->size = (Uint64)st.st_size;
        info->create_time = info->modify_time = info->access_time = (SDL_Time)st.st_mtime * SDL_NS_PER_SECOND;
    }
    return true;
}

/* As in SDL, the callback gets the directory with a separator on the end. */
bool SDL_EnumerateDirectory(const char *path, SDL_EnumerateDirectoryCallback callback, void *userdata) {
    char prefix[1024];
    size_t length = strlen(path);
    if (length + 2 > sizeof(prefix)) return false;
    memcpy(prefix, path, length + 1);
    if (length && prefix[length - 1] != '/') {
        prefix[length] = '/';
        prefix[length + 1] = 0;
    }
    DIR *dir = opendir(path);
    if (!dir) return false;
    SDL_EnumerationResult result = SDL_ENUM_CONTINUE;
    struct dirent *entry;
    while (result == SDL_ENUM_CONTINUE && (entry = readdir(dir))) {
        if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, "..")) continue;
        result = callback(userdata, prefix, entry->d_name);
    }
    closedir(dir);
    return result != SDL_ENUM_FAILURE;
}

bool SDL_CreateDirectory(const char *path) {
    struct stat st;
    char partial[1024];
    if (SDL_strlcpy(partial, path, sizeof(partial)) >= sizeof(partial)) return false;
    for (char *p = partial + 1; *p; ++p) {
        if (*p != '/' || p[-1] == ':') continue;
        *p = 0;
        mkdir(partial, 0777);
        *p = '/';
    }
    return mkdir(partial, 0777) == 0 || (stat(partial, &st) == 0 && S_ISDIR(st.st_mode));
}

bool SDL_RemovePath(const char *path) {
    struct stat st;
    if (stat(path, &st) != 0) return errno == ENOENT;
    return (S_ISDIR(st.st_mode) ? rmdir(path) : unlink(path)) == 0;
}

/* SDL replaces an existing target; FAT's rename does not. The old file is moved aside and
 * put back if the rename fails, so a save is never lost between the two steps. */
bool SDL_RenamePath(const char *from, const char *to) {
    struct stat st;
    char aside[1024];
    if (stat(from, &st) != 0) return false;
    if (stat(to, &st) != 0) return rename(from, to) == 0;
    if (snprintf(aside, sizeof(aside), "%s.old", to) >= (int)sizeof(aside)) return false;
    unlink(aside);
    if (rename(to, aside) != 0) return false;
    if (rename(from, to) != 0) {
        rename(aside, to);
        return false;
    }
    unlink(aside);
    return true;
}

void *SDL_LoadFile(const char *path, size_t *size) {
    if (size) *size = 0;
    FILE *file = fopen(path, "rb");
    if (!file) return NULL;
    char *data = NULL;
    long length = -1;
    if (fseek(file, 0, SEEK_END) == 0 && (length = ftell(file)) >= 0 && fseek(file, 0, SEEK_SET) == 0 &&
        (data = malloc((size_t)length + 1))) {
        if (fread(data, 1, (size_t)length, file) == (size_t)length) {
            data[length] = 0;
            if (size) *size = (size_t)length;
        } else {
            free(data);
            data = NULL;
        }
    }
    fclose(file);
    return data;
}

bool SDL_SaveFile(const char *path, const void *data, size_t size) {
    FILE *file = fopen(path, "wb");
    if (!file) return false;
    bool ok = fwrite(data, 1, size, file) == size;
    return fclose(file) == 0 && ok;
}

SDL_IOStream *SDL_IOFromFile(const char *path, const char *mode) { return (SDL_IOStream *)fopen(path, mode); }

Sint64 SDL_GetIOSize(SDL_IOStream *stream) {
    struct stat st;
    return fstat(fileno((FILE *)stream), &st) == 0 ? (Sint64)st.st_size : -1;
}

size_t SDL_ReadIO(SDL_IOStream *stream, void *data, size_t size) { return fread(data, 1, size, (FILE *)stream); }

size_t SDL_WriteIO(SDL_IOStream *stream, const void *data, size_t size) {
    return fwrite(data, 1, size, (FILE *)stream);
}

bool SDL_FlushIO(SDL_IOStream *stream) { return fflush((FILE *)stream) == 0; }
bool SDL_CloseIO(SDL_IOStream *stream) { return fclose((FILE *)stream) == 0; }
