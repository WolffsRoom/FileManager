#ifndef FM_MUSIC_AT9_H
#define FM_MUSIC_AT9_H
#include "core/music.h"
int musicAt9Open(const char *path,MusicInfo *info);
void musicAt9Close(void);
void musicAt9Pause(int paused);
int musicAt9Ended(void);
double musicAt9Seconds(void);
void musicAt9Seek(double seconds);
#endif
