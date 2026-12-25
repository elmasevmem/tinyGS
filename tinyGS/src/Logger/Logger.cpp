/*
  Logger.cpp - Log class
  
  Copyright (C) 2020 -2021 @G4lile0, @gmag12 and @dev_4m1g0

  This program is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  This program is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with this program.  If not, see <https://www.gnu.org/licenses/>.
*/

#include "Logger.h"
#include "time.h"
#include "ConsoleLog.h"

char Log::logIdx = 1;
Log::LoggingLevels Log::logLevel = LOG_LEVEL;
char Log::log[MAX_LOG_SIZE] = "";
QueueHandle_t Log::logQueue = nullptr;
TaskHandle_t Log::logTask = nullptr;
bool Log::asyncEnabled = false;
// The web console buffer is written by the main loop and by the async log task, and read by the web server:
// without a lock two lines written at once mixed (a line cut off, an index byte shown in the next line)
static SemaphoreHandle_t logLock = xSemaphoreCreateMutex();

void Log::initAsync()
{
  if (asyncEnabled) return;
  
  logQueue = xQueueCreate(LOG_QUEUE_SIZE, sizeof(LogMessage));
  if (logQueue == nullptr) {
    // Cannot use Log::console here as we're initializing the async system
    // Fall back to direct serial for critical init errors
    return;
  }
  
  BaseType_t result = xTaskCreate(
    logTaskFunction,
    "LogTask",
    4096,  // Stack size
    nullptr,
    1,     // Low priority (tskIDLE_PRIORITY + 1)
    &logTask
  );
  
  if (result != pdPASS) {
    // Cannot use Log::console here as we're initializing the async system
    vQueueDelete(logQueue);
    logQueue = nullptr;
    return;
  }
  
  asyncEnabled = true;
  // Successfully initialized async logging
}

void Log::logTaskFunction(void* parameter)
{
  LogMessage msg;
  while (true) {
    if (xQueueReceive(logQueue, &msg, portMAX_DELAY) == pdTRUE) {
      // Process the log message (can block here)
      AddLog(msg.level, msg.message);
    }
  }
}

void Log::consoleAsync(const char* formatP, ...)
{
  if (!asyncEnabled) {
    // Fallback to synchronous logging
    va_list arg;
    char buffer[256];
    va_start(arg, formatP);
    vsnprintf_P(buffer, sizeof(buffer), formatP, arg);
    va_end(arg);
    AddLog(LOG_LEVEL_NONE, buffer);
    return;
  }
  
  LogMessage msg;
  va_list arg;
  va_start(arg, formatP);
  vsnprintf_P(msg.message, sizeof(msg.message), formatP, arg);
  va_end(arg);
  msg.level = LOG_LEVEL_NONE;
  
  // Non-blocking send - if queue is full, drop the message
  if (xQueueSend(logQueue, &msg, 0) != pdTRUE) {
    // Queue full - message dropped (silent failure to avoid recursion)
  }
}

void Log::errorAsync(const char* formatP, ...)
{
  if (!asyncEnabled) {
    // Fallback to synchronous logging
    va_list arg;
    char buffer[256];
    va_start(arg, formatP);
    vsnprintf_P(buffer, sizeof(buffer), formatP, arg);
    va_end(arg);
    AddLog(LOG_LEVEL_ERROR, buffer);
    return;
  }
  
  LogMessage msg;
  va_list arg;
  va_start(arg, formatP);
  vsnprintf_P(msg.message, sizeof(msg.message), formatP, arg);
  va_end(arg);
  msg.level = LOG_LEVEL_ERROR;
  
  // Non-blocking send - if queue is full, drop the message
  if (xQueueSend(logQueue, &msg, 0) != pdTRUE) {
    // Queue full - message dropped
  }
}

void Log::debugAsync(const char* formatP, ...)
{
  if (!asyncEnabled) {
    // Fallback to synchronous logging
    va_list arg;
    char buffer[321];
    va_start(arg, formatP);
    vsnprintf_P(buffer, sizeof(buffer), formatP, arg);
    va_end(arg);
    AddLog(LOG_LEVEL_DEBUG, buffer);
    return;
  }
  
  LogMessage msg;
  va_list arg;
  va_start(arg, formatP);
  vsnprintf_P(msg.message, sizeof(msg.message), formatP, arg);
  va_end(arg);
  msg.level = LOG_LEVEL_DEBUG;
  
  // Non-blocking send - if queue is full, drop the message
  if (xQueueSend(logQueue, &msg, 0) != pdTRUE) {
    // Queue full - message dropped
  }
}

void Log::console(const char* formatP, ...)
{
  va_list arg;
  char buffer[256];
  va_start(arg, formatP);
  vsnprintf_P(buffer, sizeof(buffer), formatP, arg);
  va_end(arg);
  AddLog(LOG_LEVEL_NONE, buffer);
}

void Log::error(const char* formatP, ...)
{
  va_list arg;
  char buffer[256];
  va_start(arg, formatP);
  vsnprintf_P(buffer, sizeof(buffer), formatP, arg);
  va_end(arg);
  AddLog(LOG_LEVEL_ERROR, buffer);
}

void Log::info(const char* formatP, ...)
{
  va_list arg;
  char buffer[256];
  va_start(arg, formatP);
  vsnprintf_P(buffer, sizeof(buffer), formatP, arg);
  va_end(arg);
  AddLog(LOG_LEVEL_INFO, buffer);
}

void Log::debug(const char* formatP, ...)
{
  va_list arg;
  char buffer[321];
  va_start(arg, formatP);
  vsnprintf_P(buffer, sizeof(buffer), formatP, arg);
  va_end(arg);
  AddLog(LOG_LEVEL_DEBUG, buffer);
}

// Based on arendst/Tasmota addLog (support.ino)
void Log::AddLog(Log::LoggingLevels level, const char* logData)
{
  if (level > Log::logLevel)
    return;

  ConsoleLog::add(logData);   // also kept in flash, downloadable from the dashboard

  char timeStr[10];  // "13:45:21 "
  time_t currentTime = time (NULL);
  if (currentTime > 0 && ConsoleLog::clockSet()) {
      struct tm *timeinfo = localtime (&currentTime);
      snprintf_P (timeStr, sizeof (timeStr), "%02d:%02d:%02d ", timeinfo->tm_hour, timeinfo->tm_min, timeinfo->tm_sec);
  }
  else {
      snprintf(timeStr, sizeof(timeStr), "+%lus ", (unsigned long)(millis() / 1000) % 100000UL);   // clock not set yet
  }
  
  // Serial no bloqueante - verificar espacio disponible antes de escribir
  size_t timeLen = strlen(timeStr);
  size_t dataLen = strlen(logData);
  size_t totalLen = timeLen + dataLen + 1;  // +1 para '\n'
  size_t available = Serial.availableForWrite();
  
  if (available >= totalLen) {
    // Hay espacio suficiente - escribir todo
    Serial.print(timeStr);
    Serial.println(logData);
  } else if (available > timeLen + 10) {
    // Espacio parcial - escribir timestamp + lo que quepa del mensaje (truncado)
    Serial.print(timeStr);
    size_t toWrite = available - timeLen - 4;  // -4 para "...\n"
    Serial.write((const uint8_t*)logData, toWrite);
    Serial.println("...");
  }
  // Si no hay espacio suficiente, no escribimos al Serial
  // El log se guarda igualmente en el buffer interno para la web

  // Delimited, zero-terminated buffer of log lines.
  // Each entry has this format: [index][log data]['\1']
  if (logLock) xSemaphoreTake(logLock, portMAX_DELAY);
  while (logIdx == log[0] ||  // If log already holds the next index, remove it
          strlen(log) + strlen(logData) + 13 > MAX_LOG_SIZE)  // 13 = idx + time + '\1' + '\0'
  {
    char* it = log;
    it++;                                // Skip web_log_index
    it += strchrspn(it, '\1');           // Skip log line
    it++;                                // Skip delimiting "\1"
    memmove(log, it, MAX_LOG_SIZE -(it-log));  // Move buffer forward to remove oldest log line
  }
  
  size_t used = strlen(log);   // appended (printing the buffer into itself is undefined)
  snprintf_P(log + used, sizeof(log) - used, PSTR("%c%s%s\1"), logIdx++, timeStr, logData);

  logIdx &= 0xFF;
  if (!logIdx) 
    logIdx++;       // Index 0 is not allowed as it is the end of char string*/
  if (logLock) xSemaphoreGive(logLock);
}

size_t Log::copyLog(uint32_t idx, char* out, size_t n)
{
  if (logLock) xSemaphoreTake(logLock, portMAX_DELAY);
  char* p;
  size_t len;
  getLog(idx, &p, &len);
  size_t l = 0;
  if (len && n) {
    l = len - 1 < n - 1 ? len - 1 : n - 1;   // without the closing '\1'
    memcpy(out, p, l);
    out[l] = 0;
  }
  if (logLock) xSemaphoreGive(logLock);
  return l;
}

void Log::getLog(uint32_t idx, char** entry_pp, size_t* len_p)
{
  char* entry_p = nullptr;
  size_t len = 0;

  if (idx) {
    char* it = log;
    do {
      uint32_t cur_idx = *it;
      it++;
      size_t tmp = strchrspn(it, '\1');
      tmp++;                             // Skip terminating '\1'
      if (cur_idx == idx) {              // Found the requested entry
        len = tmp;
        entry_p = it;
        break;
      }
      it += tmp;
    } while (it < log + MAX_LOG_SIZE && *it != '\0');
  }
  *entry_pp = entry_p;
  *len_p = len;
}

// Get span until single character in string
size_t Log::strchrspn(const char *str1, int character)
{
  size_t ret = 0;
  char *start = (char*)str1;
  char *end = strchr(str1, character);
  if (end) ret = end - start;
  return ret;
}

char Log::getLogIdx()
{
  return logIdx;
}

void Log::setLogLevel(LoggingLevels level)
{
  logLevel = level;
}

void Log::log_packet(uint8_t *packet, size_t size){
  //Print out Packet Data in Hex/ASCII form
  const int bytes_per_line=16;
  const int longLinea=bytes_per_line*3;//Add the space after each byte
  char cadena[longLinea+1];
  char ascii[bytes_per_line+1];
  int j=0; int k=0;
  Log::consoleAsync(PSTR("-----------------------------------------------------------------"));
  for (int i=0;i<size;i++){
      j=3*(i%bytes_per_line); //Index for the Hex Data
      k=(i%bytes_per_line); //Index for the ASCII Data
      //Preparation of the Hex data line
      sprintf(cadena + j, "%02X ", packet[i]);
      //Preparation of the ASCII data line
      if (packet[i]>=32 && packet[i]<127){
        sprintf(ascii + k, "%c", packet[i]);
      }else{
        sprintf(ascii + k, "%c", 0x2E);
      }
      //Check for end of line or end of packet
      if ((k==bytes_per_line-1) || i==size-1) {
        //If end of packet fill in with spaces
        if (i==size-1){
          int m=0;
          //Add spaces until complete Hex Data Linea
          for (m=j+3;m<(longLinea);m+=3){
            sprintf(cadena + m, "   ");
          }
          int n=0;
          //Add spaces until complete ASCII Line
          for (n=k+1;n<(bytes_per_line);n++){
            sprintf(ascii + n, " ");
          }
        }
        cadena[longLinea]=0;
        ascii[bytes_per_line]=0;
        //Final Data/ASCII Line print on screen
        Log::consoleAsync(PSTR("%s %s"),cadena,ascii);
        cadena[0]=0;
        ascii[0]=0;
        }
  }
  Log::consoleAsync(PSTR("-----------------------------------------------------------------"));
}

void Log::log_packet_hex(uint8_t *packet, size_t size){
  // Packet bytes as 16 per line with their ASCII, as the other packet dumps: the dashboard console shows them
  // as one block, and they are not written to the flash console log
  char line[16 * 3 + 2 + 16 + 1];
  for (size_t i = 0; i < size; i += 16) {
    size_t n = size - i < 16 ? size - i : 16;
    int p = 0;
    for (size_t k = 0; k < 16; k++)
      p += k < n ? sprintf(line + p, "%02X ", packet[i + k]) : sprintf(line + p, "   ");
    line[p++] = ' ';
    for (size_t k = 0; k < n; k++)
      line[p++] = (packet[i + k] >= 32 && packet[i + k] < 127) ? (char)packet[i + k] : '.';
    line[p] = 0;
    Log::consoleAsync(PSTR("%s"), line);
  }
}

void Log::log_packet_ax25(uint8_t *packet, size_t size){
  //Print out the ax25 header in first place and the payload as Hex/ASCII form
  const int bytes_per_line=16;
  const int longLinea=bytes_per_line*3;//Add the space after each byte
  char cadena[longLinea+1];
  char ascii[bytes_per_line+1];
  int j=0; int k=0;
 
  // Usar buffer en stack con tamaño máximo razonable
  // Si size es muy grande, limitamos para evitar stack overflow
  const size_t max_packet_size = 512;
  uint8_t packet_aux_buffer[max_packet_size];
  uint8_t *packet_aux = packet_aux_buffer;
  size_t effective_size = (size > max_packet_size) ? max_packet_size : size;

  if (size>=16){
  //////////////////////////////////////////////////////////////////////
  // AX.25 HEADER
  //////////////////////////////////////////////////////////////////////
  //--------------------------- AX.25 HEADER ---------------------------
  //XX XX XX XX XX XX XX | Destination Address.....: DDDDDD     SSID: XX
  //XX XX XX XX XX XX XX | Source Address..........: SSSSSS     SSID: XX
  //XX                   | Control.................: DEC
  //XX                   | PID.....................: DEC
  //--------------------------------------------------------------------
  /////////////////////////////
  //6 bytes Destination Address
  /////////////////////////////
  uint8_t byte_aux=0;
  for (int i=0;i<6;i++){
    /*
    For the Destination Address and Source Address before getting the ASCII value
    of each byte, the byte should be shifted one bit to the RIGHT, in this way, 
    a bit zero is inserted by the LEFT. 
    */
    byte_aux=packet[i]>>1;
    if (byte_aux>=32 and byte_aux<=127){
      sprintf(ascii + i, "%c", byte_aux);
    }else{
      sprintf(ascii + i, "%c", 32);
    }
  }
  Log::consoleAsync(PSTR("------------------------- AX.25 HEADER --------------------------"));
  Log::consoleAsync(PSTR("%02X %02X %02X %02X %02X %02X %02X | Destination Address.....: %s  SSID: %i")
                     ,packet[0],packet[1],packet[2],packet[3],packet[4],packet[5],packet[6]
                     ,ascii,(packet[6]&(0x1E))>>1);
  ascii[0]=0;
  /////////////////////////////
  //6 bytes Source Address
  /////////////////////////////
  for (int i=7;i<13;i++){
    byte_aux=packet[i]>>1;
    if (byte_aux>=32 and byte_aux<=127){
     sprintf(ascii + i-7, "%c", byte_aux);
    }else{
     sprintf(ascii + i-7, "%c", 32);
    }
  }
  Log::consoleAsync(PSTR("%02X %02X %02X %02X %02X %02X %02X | Source Address..........: %s  SSID: %i")
                     ,packet[7],packet[8],packet[9],packet[10],packet[11],packet[12],packet[13]
                     ,ascii,(packet[13]&(0x1E))>>1);
  ascii[0]=0;
  //1 byte  Control
  Log::consoleAsync(PSTR("%02X                   | Control.................: %03i"),packet[14],packet[14]);
  //1 byte  PID
  Log::consoleAsync(PSTR("%02X                   | PID.....................: %03i"),packet[15],packet[15]);

  ////////////////////////////////////////////////////////////////////////////////////////
  //AX.25 PAYLOAD
  ////////////////////////////////////////////////////////////////////////////////////////
  int counter=0;
  size_t copy_size = (size > effective_size) ? effective_size : size;
  for (int i=16;i<copy_size;i++){
    packet_aux[counter]=packet[i];
    counter++;
    }
  Log::log_packet(packet_aux, (copy_size > 16) ? copy_size-16 : 0);
  
  }else{
    Log::consoleAsync(PSTR(" *** Length less than 16 bytes. Packet not printed ***"));
  }
}