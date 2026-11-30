// PC test of the sequential layout engine. From users/tokioka:
//   gcc -I. test/test_seqkana.c seqkana.c naginata.c -o /tmp/t && /tmp/t
// Each line is "ok name keys => romaji sent". Keys are QWERTY positions:
// a bare letter is a tap, +a and -a press and release, @N moves the clock N ms
// and ticks the engine, | shows in the output where it is, and ! is Del (it shows [DEL] when there was no prefix to drop). ~ is the
// wait between the parts of a kana typed with more than one key.
#include "naginata.h"
#include "seqkana.h"
#include <stdio.h>
#include <string.h>
static char out[512];
void ng_send_romaji(const char *r){strcat(out,r);strcat(out," ");}
void ng_ime(bool on){strcat(out,on?"[ON] ":"[OFF] ");}
void ng_tap_esc(void){strcat(out,"[ESC] ");}
void ng_wait_ms(uint16_t ms){(void)ms;strcat(out,"~ ");}
// The bottom row tap-hold keys of the boards: Z, X, C, V, M, comma and full stop.
bool ng_is_tap_hold(uint8_t p){return p==20||p==21||p==22||p==23||p==26||p==27||p==28;}
static const char *K="qwertyuiopasdfghjkl;zxcvbnm,./";
static int pos(char c){const char*p=strchr(K,c);return p?p-K:-1;}
static int fails;

static void run(const char *name,const char *sc,const char *want){
  out[0]=0; uint16_t t=1000; sq_reset();
  for(const char*p=sc;*p;){
    if(*p==' '){p++;continue;}
    if(*p=='@'){int n;sscanf(p+1,"%d",&n);t+=n;ng_tick(t);p++;while(*p>='0'&&*p<='9')p++;continue;}
    if(*p=='|'){p++;strcat(out,"| ");continue;}
    if(*p=='!'){p++; if(!ng_drop_prefix(t)) strcat(out,"[DEL] "); continue;}
    if(*p=='+'||*p=='-'){char op=*p++, c=*p++; if(op=='+')ng_press(pos(c),t);else ng_release(pos(c),t); t+=10; continue;}
    ng_press(pos(*p),t); t+=30; ng_release(pos(*p),t); t+=30; p++;
  }
  ng_flush(t+500);
  int bad=strcmp(out,want)!=0; fails+=bad;
  printf("%s %-14s %-26s => %s%s%s\n", bad?"NG":"ok", name, sc, out, bad?" want ":"", bad?want:"");
}
int main(){
  ng_sequential=true;
  ng_stroke_gap_ms=15;
  ng_youon_gap_ms=70; /* the keys of the scripts go down 60 ms apart */
  run("ko","w","ko ");
  run("prefix kept","k @900 w","m ~ i ");
  run("prefix timeout","k @1100 w","k ~ o ");
  run("prefix held","+k @1500 w -k","m ~ i ");
  run("esc","q","[ESC] ");
  run("esc after kana","wq","ko [ESC] ");
  run("D same hand","dw","k ~ ko ");
  run("mi K","kw","m ~ i ");
  run("ha","kd","h ~ a ");
  run("ke","dk","k ~ e ");
  run("ra","dl","r ~ a ");
  run("ltu same","ds","ltu ~ i ");
  run("ltu K","kj","ltu ~ nn ");
  run("DD same","dds","h ~ u ");
  run("DD opp","ddj","s ~ s ~ a ");
  run("KK same","kkj","s ~ a ");
  run("KK opp","kks","h ~ h ~ u ");
  run("K then L","kl/","g ~ g ~ i ");
  run("ga","lf","g ~ a ");
  run("ba","ld","b ~ a ");
  run("ge","lk","g ~ e ");
  run("bo","le","b ~ o ");
  run("vu","lu","v ~ u ");
  run("be","lg","b ~ e ");
  run("L yo plain","lc","y ~ o ");
  run("pa","pd","p ~ a ");
  run("pi","ph","p ~ i ");
  run("sha","iz","s ~ ya ");
  run("nya chord",";z","n ~ ya ");
  run("nya via L","+; +l +z -; -l -z","ni y ~ a ");
  run("nyo chord",";c","n ~ yo ");
  run("kyou","/r","k ~ you ");
  run("syuu","iu","s ~ yuu ");
  run("siu via L","+i +l +u -i -l -u","si u ");
  run("vu after si","ilu","si v ~ u ");
  run("sio via L","+i +l +r -i -l -r","si o ");
  run("gyo","l/c","g ~ y ~ o ");
  run("pyo","phc","p ~ y ~ o ");
  run("roll ka-i","+f +s -f -s","ka ~ i ");
  run("roll rev rel","+f +s -s -f","ka ~ i ");
  run("held prefix","+d +j -j -d","s ~ a ");
  run("held same","+d +s -s -d","ltu ~ i ");
  run("fi","p +y +s -y -s","f ~ i ");
  run("je onchoku","p +x +a -x -a","j ~ e ");
  run("ze is no gairaion","p +. +a -. -a","t ~ o ");
  run("pu group1","p +s -s","p ~ u ");
  run("P no match","p +h +j -h -j","p ~ i nn ");
  run("fa on tick","p +y +d @60 | -y -d","f ~ a | ");
  run("fa waits","p +y +d @40 | -d -y","| f ~ a ");
  run("fa seq","pyd","f ~ a ");
  run("dhi then ka held d","p +m +; +s -; -s f | -m","d ~ h ~ i | k ~ a ");
  run("small a","llv","l ~ a ");
  run("small u front first","llu","l ~ u ");
  run("small wa via D","lldu","l ~ w ~ a ");
  run("small ke","llk","l ~ k ~ e ");
  run("small ka","llf","l ~ k ~ a ");
  run("small tu","lln","l ~ t ~ u ");
  run("small none gives front","llw","k ~ o ");
  run("small ya after ki","/llz","ki l ~ y ~ a ");
  run("la","pwd","l ~ a ");
  run("li held","p +w +s -w -s","l ~ i ");
  run("lka","pwhd","l ~ k ~ a ");
  run("lke","pwha","l ~ k ~ e ");
  run("lwa","pwud","l ~ w ~ a ");
  run("ltu","pwje","l ~ t ~ u ");
  run("lyo","pwof","l ~ y ~ o ");
  run("kya after a pause","/ @500 z","ki ya ");
  run("kyou after a pause","/ @500 r","ki o ");
  run("kya slow","/ @400 z","ki ya ");
  run("kya reversed","+z +/ -z -/","k ~ ya ");
  run("kyuu reversed","+u +/ -u -/","k ~ yuu ");
  run("gya reversed","l +z +/ -z -/","g ~ y ~ a ");
  run("ya then ki","z @100 /","ya ki ");
  run("ime off","+f +g -g -f","[OFF] ");
  run("ime on","+j +h -h -j","[ON] ");
  run("ime on then kana","+h +j -j -h a","[ON] to ");
  run("nna rolled","+j @20 +h @30 -j @40 -h","nn ~ na ");
  run("nna typed","jh","nn ~ na ");
  run("bang chord","+r +t -t -r","! ");
  run("bang chord reversed","+t +r -r -t","! ");
  run("question chord","+u +y -y -u","? ");
  run("bang back","kt","! ");
  run("nao comma rolled","h @200 +r @20 +t @30 -r @40 -t","na o ~ , ");
  run("maru u rolled","+y @20 +u @30 -y @40 -u",". ~ u ");
  run("ltu bang","dn +r +t -t -r","l ~ tu ~ ! ");
  run("ka alone","f","ka ");
  run("ja","l +i +z -i -z","j ~ a ");
  run("jou","l +i +r -i -r","j ~ o ~ u ");
  run("ltu alone at end","dn","l ~ tu ");
  run("ltu before ni","dn;","l ~ tu ~ ni ");
  run("ltu before a","dnkv","l ~ tu ~ a ");
  run("ltu kya","dn +/ +z -/ -z","k ~ k ~ y ~ a ");
  run("ltu twice","dndnf","l ~ tu k ~ k ~ a ");
  run("hya no prefix","+h +z -h -z","h ~ ya ");
  run("hya reversed no prefix","+z +h -z -h","h ~ ya ");
  run("mya no prefix","+w +z -w -z","m ~ ya ");
  run("tya no prefix","+. +z -. -z","t ~ ya ");
  run("bya","l +h +z -h -z","b ~ y ~ a ");
  run("dya","l +. +z -. -z","d ~ y ~ a ");
  run("na alone","h @100 |","na | ");
  run("na then ya apart","h @100 z","na ya ");
  run("me on O","do","m ~ e ");
  run("hya reversed","d +z +h -z -h","h ~ y ~ a ");
  run("hya","d +h +z -h -z","h ~ y ~ a ");
  run("myo reversed","k +c +w -c -w","m ~ y ~ o ");
  run("ltu ya after D","d @100 z","y ~ ya ");
  run("u by tick","u @100 | /","u | ki ");
  run("yo si apart","c @100 i","yo si ");
  run("ya alone","z","ya ");
  run("u alone held","+u @200 -u","u ");
  run("kw then a","p +h +u -h -u d","k ~ w ~ a ");
  run("kwa held","p +h +u +d -h -u -d","k ~ w ~ a ");
  run("pi u slow","p +h @70 +u -h -u","p ~ i u ");
  run("thi seq","pj;s","t ~ h ~ i ");
  run("zye seq","p. +s +a -s -a","z ~ y ~ e ");
  run("tsa seq hold","pj +l +d -l -d","t ~ s ~ a ");
  run("pi then a","phf","p ~ i ~ ka ");
  run("cons then kana","pyw","k ~ o ");
  run("cons then Del","py!w","k ~ o ");
  run("zye cons first","p +. +s -. +a -s -a","z ~ y ~ e ");
  run("fi cons first","p +y +s -y @60 | -s","f ~ i | ");
  run("zye","p +. +s +a -. -s -a","z ~ y ~ e ");
  run("zyeku","p +. +s +d +f +z -. -s -d -f -z","z ~ y ~ e ~ k ~ u ");
  run("fann","p +y +d +v -y -d -v","f ~ a ~ n ~ n ");
  run("tyuu","p +j +s +e +f -j -s -e -f","t ~ y ~ u ~ u ");
  run("dhi held P","+p +m +; +s -m -; -s -p","d ~ h ~ i ");
  run("vowel first","p +d +y -d -y","p ~ a . ");
  run("consonant let go","p +h -h +f -f","p ~ i ~ ka ");
  run("pi si slow","p +h @70 +i -h -i","p ~ i si ");
  run("th no word","p +j @10 +; @60 -j -; s","t ~ h ~ i ");
  run("pi si fast","p +h @10 +i -h -i","p ~ i si ");
  run("dhi","p +m @10 +; @10 +s -m -; -s","d ~ h ~ i ");
  run("pitta roll","p +h +d +v -h -d -v","p ~ i t ~ ta ");
  run("other key closes","p +y +d +h -y -d -h","f ~ a n ~ a ");
  run("Del cancel","d!w","k ~ o ");
  run("Del carried","d!a","t ~ o ");
  run("Del no prefix","w!","ko [DEL] ");
  run("Del held D","+d !-d w","k ~ o ");
  run("arigatou","kvolfau","a r ~ i g ~ a to u ");
  run("gozaimasu","lwljsdm,","g ~ o z ~ a i m ~ a su ");
  run("touten","t",", ");
  run("on press","+f | -f","| ka ");
  run("prefix on next press","+k +w | -k -w","| m ~ i ");
  run("tap-hold on release","+v | -v","| ta ");
  run("inside tap-hold","+v +f | -f -v","| ta ~ ka ");
  run("after tap-hold","v +f | -f","ta | ka ");
  run("ni comma rolled","+; @10 +t -; -t","ni , ");
  run("suru roll","+, @60 +. @40 -, -.","su ru ");
  run("suru apart","+, @40 -, @20 +. @40 -.","su ru ");
  run("ltu alone","dn","l ~ tu ");
  run("nakaguro","kb","/ ");
  run("exclamation","kt","! ");
  run("question","dy","? ");
  run("ltu maru","ky","ltu ~ . ");
  run("toku arrow","dph","x ~ k ");
  run("toku arrow K","dpk","x ~ n ");
  run("toku leader","dpt","z ~ , ");
  run("toku other","dpw","k ~ o ");
  run("ltu pa","kpd","p ~ p ~ a ");
  run("ta","v","ta ");
  run("ltu ta","dv","t ~ ta ");
  run("a carried","kv f","a k ~ a ");
  run("e a carried","kx kv ws","e a k ~ o ~ i ");
  /* [ after the toku key and after L then P */
  sq_reset(); out[0]=0; ng_press(12,1); ng_release(12,2); ng_press(9,3); ng_release(9,4);
  { int c=ng_take_bracket_prefix(); printf("%s toku bracket %c\n", c=='z'?"ok":"NG", c?c:'-'); fails+=c!='z'; }
  sq_reset(); ng_press(18,1); ng_release(18,2); ng_press(9,3); ng_release(9,4);
  { int c=ng_take_bracket_prefix(); printf("%s lenticular %c\n", c=='s'?"ok":"NG", c?c:'-'); fails+=c!='s'; }
  /* a second's pause drops them */
  sq_reset(); ng_press(18,1); ng_release(18,2); ng_press(9,3); ng_release(9,4); ng_tick(1100);
  { int c=ng_take_bracket_prefix(); printf("%s lenticular timeout %c\n", c==0?"ok":"NG", c?c:'-'); fails+=c!=0; }
  sq_reset(); ng_press(12,1); ng_release(12,2); ng_press(9,3); ng_release(9,4); ng_tick(1100);
  { int c=ng_take_bracket_prefix(); printf("%s toku bracket timeout %c\n", c==0?"ok":"NG", c?c:'-'); fails+=c!=0; }
  sq_reset(); ng_press(18,1); ng_release(18,2); ng_press(9,3); ng_release(9,4); ng_tick(900);
  { int c=ng_take_bracket_prefix(); printf("%s lenticular in time %c\n", c=='s'?"ok":"NG", c?c:'-'); fails+=c!='s'; }
  /* V held for Shift before P is no gairaion chord with P; M after P is */
  sq_reset(); ng_press(23,1000); ng_press(9,1030);
  { bool c=ng_can_chord(23,9); printf("%s shift held before p\n", !c?"ok":"NG"); fails+=c; }
  sq_reset(); ng_press(9,1000); ng_press(26,1030);
  { bool c=ng_can_chord(26,9); printf("%s m after p\n", c?"ok":"NG"); fails+=!c; }
  printf("%d failures\n",fails);
  return fails != 0;
}
