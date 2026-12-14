#define DEBUG 1
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termio.h>
#include <time.h>
#include <math.h>
#include <curses.h>
#include <hiredis/hiredis.h>

/*
   Maser data come from the redis hash "maser", written every 60 s by
   maserToRedis.py (glt_maser_var.service on gltobscon) from the iMaser
   monitoring web page.  Uses the redis connection opened in gltmonitor.c.
*/
#define MASER_REDIS_KEY "maser"
#define MASER_STALE_SECONDS 180

extern redisContext *redisC;
extern struct timeval redisTimeout;

static redisReply *maserHash = NULL;

/* String value of one field of the hash, or NULL if it is not there */
static const char *maserField(const char *name) {
  size_t i;
  if (maserHash == NULL) return NULL;
  for (i = 0; i+1 < maserHash->elements; i += 2) {
    if (strcmp(maserHash->element[i]->str,name) == 0)
      return maserHash->element[i+1]->str;
  }
  return NULL;
}

/* Field formatted to two decimals, or "n/a".  The static buffers are
   used in rotation so that two calls can share one printw(). */
static const char *num(const char *name) {
  static char buf[4][32];
  static int n = 0;
  const char *s = maserField(name);
  if (s == NULL) return "n/a";
  n = (n+1) % 4;
  snprintf(buf[n],sizeof(buf[n]),"%.2f",atof(s));
  return buf[n];
}

static const char *text(const char *name) {
  const char *s = maserField(name);
  return (s == NULL) ? "n/a" : s;
}

static void readMaserHash(const char *host, int port) {
  if (maserHash != NULL) {
    freeReplyObject(maserHash);
    maserHash = NULL;
  }
  /* a hiredis context cannot be reused after an error */
  if (redisC != NULL && redisC->err) {
    redisFree(redisC);
    redisC = NULL;
  }
  if (redisC == NULL) {
    redisC = redisConnectWithTimeout(host,port,redisTimeout);
    if (redisC == NULL) return;
    if (redisC->err) {
      redisFree(redisC);
      redisC = NULL;
      return;
    }
  }
  redisSetTimeout(redisC,redisTimeout);
  maserHash = redisCommand(redisC,"HGETALL %s",MASER_REDIS_KEY);
  if (maserHash != NULL && (maserHash->type != REDIS_REPLY_ARRAY ||
                            maserHash->elements == 0)) {
    freeReplyObject(maserHash);
    maserHash = NULL;
  }
}

void maserPage(int count) {
  const char *ts;
  double age;

  if ((count % 20) == 1) {
    /*
      Initialize Curses Display
    */
    initscr();
    clear();
    move(1,1);
    refresh();
  }

  readMaserHash("192.168.1.141",6379);
  erase();

  move(1,5);
  if (maserHash == NULL) {
    standout();
    printw("Hydrogen Maser: no data from redis");
    standend();
  } else {
    ts = maserField("ts");
    age = (ts == NULL) ? -1.0 : difftime(time(NULL),(time_t)atof(ts));
    printw("Hydrogen Maser data time: %s UT ",text("date-time"));
    if (age < 0.0 || age > MASER_STALE_SECONDS) {
      move(2,5);
      standout();
      if (ts == NULL) printw("STALE? data have no timestamp");
      else printw("STALE: data are %.0f s (%.1f days) old",age,age/86400.0);
      standend();
    }
  }

  move(3,2);
  printw("---------Battery -----------");
  move(3,45);
  printw("Optimum");
  move(3,55);
  printw("Green");
  move(3,65);
  printw("Red");
  move(4,2);
  printw("| Battery voltage A/B :  %s/%s V",num("u_batt.a_v"),num("u_batt.b_v"));
  move(4,45); printw("[26,28]"); 
  move(4,55); printw("[22,30]"); 
  move(4,65); printw("[<18,>30]");
  move(5,2);
  printw("| Battery current A/B :  %s/%s A",num("i_batt.a_a"),num("i_batt.b_a"));
  move(5,45); printw("[2.5,3.5]");
  move(5,55); printw("[1.5,4.0]");
  move(5,65); printw("[<1.0,>4.5]");
  move(7,2);
  printw("--------Hydrogen pressure------");
  move(8,2);
  printw("| Pressure setting :      %s V",num("set_h_v"));
  move(8,45); printw("[4.5,6.0]");
  move(8,55); printw("[2.0,7.5]");
  move(8,65); printw("[<1.0,>8.0]");
  move(9,2);
  printw("| Pressure measurement :  %s V",num("meas._h_v"));
  move(9,45); printw("[1.0,2.5]");
  move(9,55); printw("[0.5,4.0]");
  move(9,65); printw("[<0.2,>5.0]");
  move(11,2);
  printw("-------------------------------");
  move(12,2);
  printw("| Purifier current:       %s A",num("i_pur._a"));
  move(12,45); printw("[0.5,0.8]");
  move(12,55); printw("[0.3,0.9]");
  move(12,65); printw("[<0.2,>1.0]");
  move(13,2);
  printw("| Dissociator current:    %s A",num("i_diss._a"));
  move(13,45); printw("[0.1,0.6]");
  move(13,55); printw("[0.5,4.0]");
  move(13,65); printw("[<0.05,>0.7]");
  move(14,2);
  printw("| Dissociator light:      %s V",num("h_light_v"));
  move(14,45); printw("[1.5,4.5]");
  move(14,55); printw("[1.0,5.0]");
  move(14,65); printw("[<0.5,>5.0]");
  move(16,2);
  printw("--------Heaters----------------");
  move(17,2);
  printw("| Internal top:           %s V",num("it_heater_v"));
  move(17,45); printw("[0.5,2.0]");
  move(17,55); printw("[0.2,4.0]");
  move(17,65); printw("[<0.1,>4.5]");
  move(18,2);
  printw("| Internal bottom:        %s V",num("ib_heater_v"));
  move(19,2);
  printw("| Internal side:          %s V",num("is_heater_v"));
  move(20,2);
  printw("| Thermal ctrl unit :     %s V",num("utc_heater_v"));
  move(21,2);
  printw("| External side:          %s V",num("es_heater_v"));
  move(22,2);
  printw("| External bottom:        %s V",num("eb_heater_v"));
  move(23,2);
  printw("| Isolator :              %s V",num("i_heater_v"));
  move(24,2);
  printw("| Tube :                  %s V",num("t_heater_v"));
  move(26,2);
  printw("-------------------------------");
  move(27,2);
  printw("| Boxes temp. :           %s C",num("boxes_temp_c"));
  move(27,45); printw("[39,50]");
  move(27,55); printw("[35,60]");
  move(27,65); printw("[<30,>65]");
  move(28,2);
  printw("| Boxes current :         %s A",num("i_boxes_a"));
  move(28,45); printw("[0.1,0.6]");
  move(28,55); printw("[0.05,0.7]");
  move(28,65); printw("[<0.02,>0.8]");
  move(29,2);
  printw("| Ambient temp. :         %s C",num("amb.temp._c"));
  move(29,45); printw("[21,26]");
  move(29,55); printw("[21,29]");
  move(29,65); printw("[<0,>40]");
  move(31,2);
  printw("-------------------------------");
  move(32,2);
  printw("| C-field voltage :       %s V",num("c_field_v"));
  move(32,45); printw("not used");
  move(33,2);
  printw("| Varactor voltage :      %s V",num("u_varactor_v"));
  move(33,45); printw("[1.5,8.0]");
  move(33,55); printw("[0.5,9.5]");
  move(33,65); printw("[<0,>10]");
  move(34,2);
  printw("| External high voltage:  %s V",num("u_ht_ext._kv"));
  move(34,45); printw("[3.0,4.0]");
  move(34,55); printw("[2.5,4.0]");
  move(34,65); printw("[<1.0,>5.0]");
  move(35,2);
  printw("| External high current:  %s A",num("i_ht_ext_ua"));
  move(35,45); printw("[1,50]");
  move(35,55); printw("[1,90]");
  move(35,65); printw("[<0,>150]");
  move(36,2);
  printw("| Internal high voltage:  %s V",num("u_ht_int._kv"));
  move(36,45); printw("[3,4]");
  move(36,55); printw("[2.5,4.0]");
  move(36,65); printw("[<1,>5]");
  move(37,2);
  printw("| Internal high current:  %s A",num("i_ht_int._ua"));
  move(37,45); printw("[1,50]");
  move(37,55); printw("[1,90]");
  move(37,65); printw("[<0,>150]");
  move(39,2);
  printw("-------------------------------");
  move(40,2);
  printw("| Hydrogen storage pres.: %s bar",num("h_st.pres._bar"));
  move(40,45); printw("[0.9,3.0]");
  move(40,55); printw("[0.8,3.0]");
  move(40,65); printw("[<0.75,>3.1]");
  move(41,2);
  printw("| Hydrogen storage heat.: %s V",num("h_st._heat_v"));
  move(41,45); printw("[5,15]");
  move(41,55); printw("[1,19]");
  move(41,65); printw("[<0.5,>20]");
  move(42,2);
  printw("| Pirani heater:          %s V",num("pirani_heat._v"));
  move(42,45); printw("[5,15]");
  move(42,55); printw("[1,19]");
  move(42,65); printw("[<0.5,>20]");
  move(44,2);
  printw("-------------------------------");
  move(45,2);
  printw("| UOCXO 100 MHz :         %s V",num("u_ocxo100mhz_v"));
  move(45,45); printw("[1,5]");
  move(45,55); printw("[1,5]");
  move(45,65); printw("[<0.5,>5.5]");
  move(46,2);
  printw("| 405 kHz Amplitude :     %s V",num("u_405khz_v"));
  move(46,45); printw("[6,12]");
  move(46,55); printw("[5,12.5]");
  move(46,65); printw("[<1.0,>13.5]");
  move(47,2);
  printw("| OCXO Varicap volt.:     %s V",num("u_ocxo_v"));
  move(47,45); printw("[2,8]");
  move(47,55); printw("[1,9]");
  move(47,65); printw("[<0.1,>9.9]");
  move(49,2);
  printw("------Power Supplies-----------");
  move(50,2);
  printw("| +24V                    %s V",num("+24_vdc_v"));
  move(50,45); printw("[23,25]");
  move(50,55); printw("[23.5,25.5]");
  move(50,65); printw("[<22,>27]");
  move(51,2);
  printw("| +15                     %s V",num("+15_vdc_v"));
  move(51,45); printw("[14,16]");
  move(51,55); printw("[13.5,16.5]");
  move(51,65); printw("[<12,>18]");
  move(52,2);
  printw("| -15V                    %s V",num("-15_vdc_v"));
  move(52,45); printw("[-16,-14]");
  move(52,55); printw("[-16.5,-13.5]");
  move(52,65); printw("[<-18,>-12]");
  move(53,2);
  printw("| +5V                     %s V",num("+5_vdc_v"));
  move(53,45); printw("[4.8,5.2]");
  move(53,55); printw("[4.5,5.5]");
  move(53,65); printw("[<3,>7]");
  move(54,2);
  printw("| -5V                     %s V",num("-5_vdc_v"));
  move(54,45); printw("N/A");
  move(54,55); printw("N/A");
  move(54,65); printw("N/A");
  move(55,2);
  printw("| +8V                     %s V",num("+8_vdc_v"));
  move(55,45); printw("[7.5,8.2]");
  move(55,55); printw("[7.4,8.5]");
  move(55,65); printw("[<6,>10]");

  move(18,45);
  printw("-------------------------------");
  move(20,45);
  printw("| LOCK 100 MHz:   %s",text("lock_100mhz"));
  move(21,45);
  printw("| Main PLL LOCK : %s",text("lock"));
  move(22,45);
  printw("| DDS (Hz) :  %s",text("dds"));
  move(24,45);
  printw("-------------------------------");

  refresh();
}
