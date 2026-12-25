// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      esp32.c
//      Purpose :   The Aquarius+'s ESP32 : its messages.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A message is $80 to $F4, to start it, then a command and what it needs to $F5, a byte at
//      a time. The command is done as soon as the last byte it needs comes, and the reply waits
//      to be read from $F5. The Z80 sees it done at once, however long a file takes : the
//      machine waits. Only the network's replies come later (esp32_files.c). documents/development/hardware.md has the commands.
//

#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "esp32_module_local.h"
#include "aquarius_module.h"

#define BUFFER_SIZE     (0x10000 + 16)                                              // The most a message or a reply can be
#define VERSION_TEXT    "1.0"

enum {
    RESET = 0x01,VERSION = 0x02,GETDATETIME = 0x03,KEYMODE = 0x08,GETMOUSE = 0x0C,GETGAMECTRL = 0x0E,GETMIDIDATA = 0x0F,
    OPEN = 0x10,CLOSE,READ,WRITE,SEEK,TELL,OPENDIR,CLOSEDIR,READDIR,DELETE,RENAME,MKDIR,CHDIR,STAT,GETCWD,CLOSEALL,
    OPENDIR83 = 0x20,READLINE,OPENDIREXT,LSEEK,LOADFPGA = 0x40
};

static uint8_t *message = NULL;                                                     // As much of it as has come
static int messageLength = 0;
static uint8_t lateMessage;                                                         // The message the network is doing
static uint8_t *reply = NULL;                                                       // The reply waiting, and how much
static int replyStart = 0,replyLength = 0;                                          // has been read

// *******************************************************************************************
//
//                                          The reply
//
// *******************************************************************************************

void ESPReply(uint8_t data) { if (replyLength < BUFFER_SIZE) reply[replyLength++] = data; }
void ESPReplyWord(uint32_t data) { ESPReply(data);ESPReply(data >> 8); }
void ESPReplyLong(uint32_t data) { ESPReplyWord(data);ESPReplyWord(data >> 16); }
void ESPReplyText(const char *text) { do ESPReply(*text); while (*text++ != '\0'); }

// *******************************************************************************************
//
//                                         The messages
//
// *******************************************************************************************

/**
 * @return     true if the message ends with text (names, ending in 0) and all of it has come.
 *
 * @param[in]  start  Where it starts
 * @param[in]  count  How many there are
 */
static bool _HasText(int start,int count) {
    if (messageLength <= start || message[messageLength - 1] != 0) return false;
    for (int i = start;i < messageLength;i++) if (message[i] == 0) count--;
    return count <= 0;
}

/**
 * @return     true if the whole message has come. One that isn't known has, at once.
 */
static bool _IsComplete(void) {
    switch (message[0]) {
        case GETDATETIME: case KEYMODE: case GETGAMECTRL: case CLOSE: case TELL: case CLOSEDIR: case READDIR:
            return messageLength >= 2;
        case GETMIDIDATA:
            return messageLength >= 3;
        case READ: case READLINE:
            return messageLength >= 4;
        case WRITE:
            return messageLength >= 4 && messageLength >= 4 + (message[2] | (message[3] << 8));
        case SEEK:
            return messageLength >= 6;
        case LSEEK:
            return messageLength >= 7;
        case OPENDIR: case OPENDIR83: case DELETE: case MKDIR: case CHDIR: case STAT: case LOADFPGA:
            return _HasText(1,1);
        case OPEN:
            return _HasText(2,1);
        case OPENDIREXT:
            return _HasText(4,1);
        case RENAME:
            return _HasText(1,2);
    }
    return true;
}

/**
 * @brief      The date and time, as YYYYMMDDHHMMSS.
 */
static void _DateTime(int type) {
    if (type != 0) { ESPReply(ESPERR_PARAMETER);return; }
    char text[32];
    time_t now = time(NULL);
    strftime(text,sizeof(text),"%Y%m%d%H%M%S",localtime(&now));
    ESPReply(0);ESPReplyText(text);
}

/**
 * @brief      The reply to READ, whose data is already there, after the 3 bytes before it.
 */
static void _ReplyRead(int count) {
    if (count == ESP_LATER) return;
    if (count < 0) { ESPReply(count);return; }
    ESPReply(0);ESPReplyWord(count);
    replyLength += count;
}

/**
 * @brief      READ : the size is before the data, so leave room for it.
 */
static void _Read(int file,int size) {
    int start = replyLength;
    if (start + size + 3 > BUFFER_SIZE) size = BUFFER_SIZE - start - 3;             // (Only if other replies weren't read)
    _ReplyRead(ESPRead(file,reply + start + 3,size));
}

/**
 * @brief      Reply with an error, or 0 and a number.
 */
static void _ReplyNumber(int32_t n,bool isLong) {
    if (n == ESP_LATER) return;
    if (n < 0) { ESPReply(n);return; }
    ESPReply(0);
    if (isLong) ESPReplyLong(n); else ESPReplyWord(n);
}

/**
 * @brief      STAT and READDIR : the date, time, attributes and size.
 */
static void _ReplyInfo(const FSOBJECTINFO *info) {
    ESPReplyWord(info->date);ESPReplyWord(info->time);
    ESPReply(info->isDirectory ? 1 : 0);
    ESPReplyLong(info->size);
}

/**
 * @brief      Reply to a message that had to wait for the network, if that has answered.
 *
 * @param[in]  wait  Wait until it does
 */
static void _FinishLate(bool wait) {
    int result;
    if (!ESPLateResult(wait,&result,reply + replyLength + 3)) return;
    if (lateMessage == OPEN) ESPReply(result);
    if (lateMessage == READ) _ReplyRead(result);
    if (lateMessage == WRITE) _ReplyNumber(result,false);
}

/**
 * @brief      Do the message.
 */
static void _Execute(void) {
    if (ESPIsLate() && message[0] != RESET && message[0] != CLOSEALL) _FinishLate(true); // It didn't wait for the reply. (Those
                                                                                    // two forget it.)
    lateMessage = message[0];
    const char *text = (const char *)message;
    char path[ESP_PATH_SIZE + 5];
    FSOBJECTINFO info;
    const char *name;
    int file = message[1],size = message[2] | (message[3] << 8);
    int32_t offset = size | (message[4] << 16) | ((uint32_t)message[5] << 24),result;
    switch (message[0]) {
        case RESET:                                                                 // (There is no reply.)
            ESPReset();break;
        case VERSION:
            ESPReplyText(VERSION_TEXT);break;
        case GETDATETIME:
            _DateTime(message[1]);break;
        case KEYMODE:
            AQKeyboardSetMode(message[1]);ESPReply(0);break;
        case GETMOUSE: case GETGAMECTRL: {
            uint8_t data[8];
            bool ok = (message[0] == GETMOUSE) ? AQGetMouse(data) : AQGetGamepad(message[1],data);
            ESPReply(ok ? 0 : ESPERR_NOTFOUND);
            for (int i = 0;i < (message[0] == GETMOUSE ? 5 : 8) && ok;i++) ESPReply(data[i]);
            break;
        }
        case GETMIDIDATA:                                                           // There is never any.
            ESPReply(0);ESPReplyWord(0);break;
        case OPEN:
            result = ESPOpen(message[1],text + 2);
            if (result != ESP_LATER) ESPReply(result);
            break;
        case CLOSE:
            ESPReply(ESPClose(file));break;
        case READ:
            _Read(file,size);break;
        case WRITE:
            _ReplyNumber(ESPWrite(file,message + 4,size),false);break;
        case SEEK:
            result = ESPSeek(file,offset < 0 ? INT32_MAX : offset,0);ESPReply(result < 0 ? result : 0);break;
        case LSEEK:
            _ReplyNumber(ESPSeek(file,offset,message[6]),true);break;
        case TELL:
            _ReplyNumber(ESPTell(file),true);break;
        case READLINE:
            result = ESPReadLine(file,(char *)message,size);
            ESPReply(result);
            if (result == 0) ESPReplyText(text);
            break;
        case OPENDIR:
            ESPReply(ESPOpenDirectory(text + 1,0,0));break;
        case OPENDIR83:
            ESPReply(ESPOpenDirectory(text + 1,DIR_SHORT,0));break;
        case OPENDIREXT:
            ESPReply(ESPOpenDirectory(text + 4,message[1],size));break;
        case CLOSEDIR:
            ESPReply(ESPCloseDirectory(file));break;
        case READDIR:
            result = ESPReadDirectory(file,&info,&name);
            ESPReply(result);
            if (result == 0) { _ReplyInfo(&info);ESPReplyText(name); }
            break;
        case DELETE:
            ESPReply(ESPDelete(text + 1));break;
        case RENAME:
            ESPReply(ESPRename(text + 1,text + 1 + strlen(text + 1) + 1));break;
        case MKDIR:
            ESPReply(ESPMakeDirectory(text + 1));break;
        case CHDIR:
            ESPReply(ESPChangeDirectory(text + 1));break;
        case STAT:
            result = ESPStatus(text + 1,&info);
            ESPReply(result);
            if (result == 0) _ReplyInfo(&info);
            break;
        case GETCWD:
            ESPGetDirectory(path);
            ESPReply(0);ESPReplyText(path);break;
        case LOADFPGA:                                                              // There is only the Aquarius+.
            result = ESPStatus(text + 1,&info);
            ESPReply(result < 0 ? result : info.isDirectory ? ESPERR_PARAMETER : ESPERR_OTHER);break;
        case CLOSEALL:
            ESPCloseAll();ESPReply(0);break;
    }
}

// *******************************************************************************************
//
//                                          The ports
//
// *******************************************************************************************

void ESPWriteControl(uint8_t data) { if (data & 0x80) messageLength = 0; }

uint8_t ESPReadControl(void) {
    if (ESPIsLate()) _FinishLate(false);
    return (replyStart < replyLength) ? 1 : 0;
}

void ESPWaitForReply(void) { if (ESPIsLate()) _FinishLate(true); }

void ESPWriteData(uint8_t data) {
    if (messageLength < BUFFER_SIZE) message[messageLength++] = data;
    if (_IsComplete()) {
        if (replyStart == replyLength) replyStart = replyLength = 0;                // (Else it goes after what is there.)
        _Execute();
        messageLength = 0;
    }
}

uint8_t ESPPeekData(void) { return (replyStart < replyLength) ? reply[replyStart] : 0; }

uint8_t ESPReadData(void) {
    uint8_t data = ESPPeekData();
    if (replyStart < replyLength) replyStart++;
    return data;
}

/**
 * @brief      Close everything, and go back to how it starts.
 */
void ESPReset(void) {
    ESPFilesReset();
    AQKeyboardSetMode(AQKEY_ON|AQKEY_ASCII);
}

/**
 * @brief      Start it.
 *
 * @param[in]  roms  Those built in, which are esp: 's files
 *
 * @return     false if there is no memory.
 */
bool ESPInitialise(const AQROM *roms) {
    espFiles = roms;
    message = malloc(BUFFER_SIZE);reply = malloc(BUFFER_SIZE);
    if (message == NULL || reply == NULL) return false;
    ESPReset();
    return true;
}
