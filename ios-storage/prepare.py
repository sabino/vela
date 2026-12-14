#!/usr/bin/env python3
"""Build the 13G36 UI from a known Cascadia checkout. Leave its helpers and boot files unchanged."""
import sys
from pathlib import Path

where=Path(__file__).resolve().parent
upstream=Path(sys.argv[1]).resolve()
output=Path(sys.argv[2]).resolve()
output.mkdir(parents=True,exist_ok=True)
def one(text,before,after):
    if text.count(before)!=1:
        raise SystemExit('Unexpected Cascadia source. Check the source revision.')
    return text.replace(before,after)
code=(upstream/'app.m').read_text()
code=one(code,'@interface CascadiaApp : NSObject', '''extern char *storageReport(const char *,unsigned,int);
extern void storageApps(void);
@interface CascadiaApp : NSObject''')
code=one(code,'int booting;','int booting, showStorage;')
code=one(code,'- (void)runStatus\n{','''- (void)runStatusWithTarget:(unsigned)choice clear:(int)clear
{''')
code=one(code,'static char out[4096];','char out[8192];')
i=code.index('if (asprintf(&js, "cascadiaStatus')
j=code.index('free(js);',i)+len('free(js);')
code=code[:i]+r'''char *report=storageReport(n ? out : NULL,choice,clear);
        if (asprintf(&js,"cascadiaStatus(%s,%.3f);window.cascadiaSpace(%s);",
                     n ? out : "null",level,report ? report : "null")>=0) {
            [self js:js];
            free(js);
        }
        free(report);'''+code[j:]
i=code.index('/* the version the app')
code=code[:i]+'''- (void)runStatus { [self runStatusWithTarget:0 clear:0]; }

- (BOOL)application:(id)application openURL:(id)url options:(id)options
{
    const char *path = [[url resourceSpecifier] UTF8String];
    if (path && (!strcmp(path,"//storage") || !strcmp(path,"storage"))) {
        showStorage=1;
        [self js:"if(window.cascadiaShowStorage)window.cascadiaShowStorage();"];
    }
    return YES;
}

'''+code[i:]
code=one(code,'if (!scheme || strcmp(scheme, "cascadia"))\n\t\treturn YES;', '''if (!scheme) return NO;
    if (strcmp(scheme, "cascadia")) return !strcmp(scheme,"file") || !strcmp(scheme,"about");''')
code=one(code,'else if (!strcmp(cmd, "boot"))','''else if (!strcmp(cmd, "storage-apps") && !booting)
        storageApps();
    else if (!strcmp(cmd,"storage-clear") && !booting)
        [self runStatusWithTarget:0 clear:1];
    else if (!strncmp(cmd,"storage-save:",13) && !booting) {
        const char *v=cmd+13;
        size_t count=strlen(v);
        if (count>=4 && count<=5 && strspn(v,"0123456789")==count)
            [self runStatusWithTarget:(unsigned)strtoul(v,NULL,10) clear:0];
    }
    else if (!strcmp(cmd, "boot"))''')
code=one(code,'- (void)webViewDidFinishLoad:(id)w\n{','''- (void)webViewDidFinishLoad:(id)w
{
    if(showStorage){
        showStorage=0;
        [self js:"if(window.cascadiaShowStorage)window.cascadiaShowStorage();"];
    }''')
html=(upstream/'www/index.html').read_text()
html=one(html,"var TARGET_BUILD = '12H321', TARGET_VERSION = '8.4.1';",
              "var TARGET_BUILD = '13G36', TARGET_VERSION = '9.3.5';")
html=one(html,'<ul class="checks" id="checks">','''<button id="vol-open" type="button"><span id="vol-open-value">Checking…</span>Storage</button>
  <ul class="checks" id="checks">''')
html=one(html,'</body>',(where/'storage.html').read_text()+'\n<script>\n'+(where/'storage.js').read_text()+'\n</script>\n</body>')
(output/'app.m').write_text(code)
(output/'index.html').write_text(html)
print("Prepared launcher and storage for iOS 9.3.5 only")
