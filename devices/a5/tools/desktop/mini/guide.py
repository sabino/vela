"""Build the illustrated guide from raw ARM Wayland captures and locker previews."""
# Archived Cascadia prototype guide. Generate the current Vela manual with scripts/guide.cjs.
from pathlib import Path
import sys
from reportlab.pdfgen.canvas import Canvas
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.lib.utils import simpleSplit, ImageReader
from reportlab.lib.colors import HexColor
root=Path(__file__).resolve().parents[3] / "build/mini"
shots=root/"shots"
out=Path(sys.argv[1])
out.parent.mkdir(exist_ok=True,parents=True)
W,H=1024,768
for f,name in [('body','Regular'),('book','Medium'),('bold','Bold'),('light','Light')]:
    pdfmetrics.registerFont(TTFont(f,'/usr/share/fonts/noto/NotoSans-'+name+'.ttf'))
pdfmetrics.registerFont(TTFont("mono","/srv/cascadia-root/usr/share/fonts/dejavu/DejaVuSansMono.ttf"))
c=Canvas(str(out),pagesize=(W,H),pageCompression=1)
c.setAuthor('Vela project')
c.setTitle('Vela  /  iPad mini 1 user guide')
c.setSubject('Touch controls, applications, Codex and system recovery for the P105 Alpine desktop')
paper='#F6F7FC'; navy='#10172E'; light='#C1CBEE'; grey='#485675'; blue='#164BC8'; mint='#7DF2CA'
white='#FFFFFF'; ink=navy
def fg(col):
    c.setFillColor(HexColor(col))
def rect(x,y,w,h,fill,r=0):
    fg(fill)
    c.roundRect(x,H-y-h,w,h,r,fill=1,stroke=0)
def line(x,y,w,col):
    rect(x,y,w,1,col)
def txt(x,y,s,size=17,f='body',col=navy,right=False,maxw=None):
    w=pdfmetrics.stringWidth(s,f,size)
    if maxw is not None: assert w <= maxw+1,(s,w,maxw)
    assert x-w >= -1 if right else x+w<=W+1,(s,w)
    fg(col);c.setFont(f,size)
    (c.drawRightString if right else c.drawString)(x,H-y,s)
    return w
def para(x,y,s,w=300,size=17,leading=24,col=grey,f='body'):
    for ln in simpleSplit(s,f,size,w):
        txt(x,y,ln,size,f,col,maxw=w)
        y+=leading
    return y
def img(name,x,y,w,r=13):
    p=shots/(name+'.png')
    a,b=ImageReader(str(p)).getSize()
    h=round(w*b/a,2)
    rect(x-4,y+3,w+8,h+6,'#D6DDED' if not dark else '#080D22',r+4)
    rect(x-2,y-2,w+4,h+4,'#1A2239',r+2)
    c.saveState()
    path=c.beginPath();path.roundRect(x,H-y-h,w,h,r)
    c.clipPath(path,stroke=0,fill=0)
    c.drawImage(str(p),x,H-y-h,w,h)
    c.restoreState()
    return y+h
def link(i,x,y,w,h):
    c.linkRect('',f'p{i}',Rect=(x,H-y-h,x+w,H-y),relative=0,thickness=0)
def url(target,x,y,caption):
    w=txt(x,y,caption,15,'book',blue)
    line(x,y+4,w,'#A2BCEB')
    c.linkURL(target,(x,H-y-9,x+w,H-y+18),relative=0,thickness=0)
def mark(x,y,col):
    for i in range(3):
        p=c.beginPath()
        p.moveTo(x,H-y-i*5)
        p.curveTo(x+12,H-y-8-i*5,x+19,H-y+13-i*5,x+31,H-y+5-i*5)
        c.setStrokeColor(HexColor(col));c.setLineWidth(2.5);c.drawPath(p)
def begin(i,title,group='THE DESKTOP',night=False):
    global dark,ink,sub,accent
    dark=night;ink=white if dark else navy;sub=light if dark else grey;accent=mint if dark else blue
    c.bookmarkPage('p'+str(i))
    c.addOutlineEntry(f'{i:02}   {title}','p'+str(i),0)
    rect(0,0,W,H,navy if dark else paper)
    mark(43,35,accent)
    txt(89,45,'CASCADIA MINI',14,'bold',ink)
    txt(980,45,group,14,'bold',accent,True)
    line(43,65,937,'#38415D' if dark else '#D9DFED')
    if i>1:
        txt(43,126,title,41,'bold',ink,maxw=938)
        line(43,704,937,'#38415D' if dark else '#D9DFED')
        txt(43,739,'CONTENTS',14,'bold',accent)
        link(2,36,708,150,56)
        txt(509,739,'iPad mini 1     /     ARMv7 preview',14,'book',sub, True)
        if i>2:
            txt(746,739,'Back',15,'book',sub)
            link(i-1,717,706,96,60)
        if i<20:
            txt(829,739,'Next',15,'book',accent)
            link(i+1,814,706,89,60)
        txt(980,739,f'{i:02}   /   20',15,'bold',ink,True)
def blocks(sets,x=43,y=198,w=285,size=17,step=24):
    for label,desc in sets:
        txt(x,y,label,20,'bold',ink,maxw=w)
        y=para(x,y+30,desc,w,size,step,sub)+25
    assert y<751,(sets[-1][0],y)
def single(i,title,shot,caption,items,group='THE DESKTOP',night=False):
    begin(i,title,group,night)
    bottom=img(shot,372,176,607)
    blocks(items,w=301)
    para(372,bottom+40,caption,610,14,19,sub,'book')
    c.showPage()
def pair(i,title,names,items,group='DAILY TOOLS',night=False):
    begin(i,title,group,night)
    for x,name,(heading,copy) in zip([43,522],names,items):
        img(name,x,165,457)
        txt(x,563,heading,22,'bold',ink,maxw=454)
        y=para(x,594,copy,452,17,23,sub)
        assert y<719,(name,y)
    c.showPage()
begin(1,'Vela','USER GUIDE     /     01',True)
for i,color in enumerate(['#1B2955','#273D78','#40579E','#4B4B95','#643E75','#493462','#28284F']):
    p=c.beginPath();p.moveTo(0,194-i*28)
    p.curveTo(350,76-i*28,560,734-i*39,1024,592-i*37)
    p.lineTo(1024,0);p.lineTo(0,0);p.close();fg(color);c.drawPath(p,fill=1,stroke=0)
txt(43,174,'Cascadia',66,'bold',white)
txt(43,248,'Mini',66,'bold',white)
txt(46,307,'A touch guide for the',22,'book',light)
txt(46,337,'first iPad mini.',22,'book',light)
img('home',395,136,581,20)
rect(46,406,220,58,white,29)
txt(74,442,'Open the guide',18,'bold',navy)
txt(240,442,'›',26,'book',blue,True)
link(2,46,406,220,58)
txt(45,652,'ARMv7 PREVIEW     /     DECEMBER 2026',15,'bold',mint)
para(45,687,'Built for Cascadia Linux with labwc. Screens come from an isolated ARM desktop and the lock screen renderer. Physical installation and sign-in are pending.',873,17,25,white)
c.showPage()
begin(2,'Find your way','QUICK INDEX')
para(43,167,'Tap a topic to jump to its page. Use Contents at the bottom of any page to come back.',911,18,26)
topics=['Home and the dock','Search and app switching','Wake and unlock','Read the charging screen','Lock Screen settings','Name and exact timers','Control Center','Display and battery','Calculator','Notes and the keyboard','Clock and Calendar','App Store','Convert, Sketch and Focus','Sign in to Codex','Your first Codex project','Install the package','Check and restore','Test results and sources']
for j,title in enumerate(topics):
    i=j+3
    x=43+(j//9)*486
    y=230+j%9*51
    txt(x,y,f'{i:02}',16,'bold',blue)
    txt(x+51,y,title,19,'book',navy)
    txt(x+443,y,'›',21,'book',blue,True)
    line(x,y+17,446,'#D8E0F0')
    link(i,x,y-30,448,48)
c.showPage()
single(3,'Home and the dock','home','The three apps in the second row appear after installation from the offline collection.',[
('Read the top row','Tap the time to open Clock. Tap the charge ring for Battery settings. Open workspace takes you to Codex.'),
('Use the dock','From left to right, the shortcuts open Files, Terminal, Codex, Settings and the App Library.'),
('Go Home','Tap Home in the top bar or press the hardware Home button once. In a built-in app you can also swipe up from the bottom edge.')])
single(4,'Find an app or switch back','library','The App Library shows the built-in apps, Linux shortcuts and any installed extras.',[
('Browse the library','Tap the multicolor square at the right end of the dock. Tap an icon to open it, or Done to go back.'),
('Search Linux apps','Tap Search on Home or Search all Linux apps in the library. Type part of a name, then choose a result.'),
('Keep work open','Home minimizes Linux windows. Tap a running app in the top bar to return. Built-in tools share one desktop process.')])
single(5,'Wake and unlock','lock','Glass uses the same wallpaper as Home. The example name and 78% charge are test data.',[
('Put it away','Press Power or choose Lock now in Control Center. The panel goes dark. The resident lock service waits for wake.'),
('Wake the display','Use Power or Home. With Double tap to wake enabled, tap the dark panel twice. Waking should bring you here.'),
('Slide to unlock','Drag the arrow all the way to the right in one horizontal motion. This is a swipe lock. Anyone with the device can open it.')], 'LOCK SCREEN',True)
pair(6,'Read the charging screen',['charge-24','charge'],[
('24%  /  Charging','Each segment represents one percentage point. The background fill and ring follow the reported charge. Both values shown here were simulated.'),
('78%  /  Charging','The bright current starts at the top, sweeps around in 5.8 seconds, fades and rests. It repeats every 8 seconds while lit and charging. Reduce motion stops it.')], 'LOCK SCREEN',True)
single(7,'Set the two sleep timers','settings','Under Lock screen style, Automatic uses Glass on battery and the battery artwork while charging. Choose either style to keep it at every wake.',[
('Auto-lock','Open Settings and tap Lock Screen. This first row controls how long the unlocked desktop can sit idle. The default is 30 seconds.'),
('Turn off after wake','This second timer limits how long a lit lock screen stays on without interaction. It starts at 10 seconds.'),
('Double tap to wake','On leaves touch powered while the panel is dark. Off asks the P105 helper to power down touch. Use Home or Power to wake.')], 'SETTINGS')
pair(8,'Personalize the lock screen',['edit','timer'],[
('Edit the name','Tap Name, edit the text, then tap Save or Done. Use 1 to 40 characters. Choose a name you are comfortable showing to anyone who wakes the iPad.'),
('Enter an exact duration','Tap the blue seconds value above the presets. Auto-lock accepts 10 to 3,600 seconds. Turn off after wake accepts 3 to 300. Tap Save to apply or Cancel to return.')], 'SETTINGS')
single(9,'Use Control Center','controls','The sample connection and charge state come from the test profile. Actual network menus use the tablet’s Linux services.',[
('Open the controls','Tap Controls on Home or the sliders at the far right of the top bar. Tap Done to return to Home.'),
('Get connected','Wi-Fi opens the network picker. Bluetooth opens the accessory menu. Use Keyboard for a text entry box in a Linux app.'),
('Adjust the screen','Drag the brightness slider. Tap Auto-rotate to hold the orientation. The Codex tile and Lock now are available here too.')],'SETTINGS')
pair(10,'Display and battery',['display','battery'],[
('Display','Dim wallpaper darkens the background independently of brightness. Reduce motion stops the charging sweep. A long Home press also toggles rotation lock.'),
('Battery','Tap the charge widget for percentage and status. Current and voltage appear only if the driver provides them. The last two rows jump to timer and brightness controls.')], 'SETTINGS')
single(11,'Calculator','calculator','Example from the ARM session. Multiplying 84 by 12 gives 1,008.',[
('Do a quick calculation','Tap 8, 4, ×, 1, 2 and =. The highlighted operator shows what happens next. The result stays in the display.'),
('Work with percentages','For a 10% increase, enter 200 + 10 % =. The answer is 220. Use ± to change the sign of an entry.'),
('Start again','AC clears the calculation. After a division by zero, enter another number. In landscape, Recent shows up to four results for this session.')],'DAILY TOOLS',True)
pair(12,'Keep a short note',['notes','writing'],[
('Pick a slot','Tap Notes, choose one of five local notes and tap Edit. The first line becomes its label. Each note holds up to 4,096 bytes. Notes stay on the tablet.'),
('Write and save','Type at the end or use Delete to back up. Shift changes case. Tap 123 for symbols. Save commits the note and Cancel discards the edit. These files are plain text.')])
pair(13,'Clock and Calendar',['clock','calendar'],[
('Time a task','Tap Start, Stop and Resume to use the stopwatch. Reset returns it to zero. The stopwatch lasts for the current desktop session. It has no alarm.'),
('Find a date','Use the arrows to change months. Tap a day for its full date. Today jumps back to the current month. Calendar is a date viewer with no account or event sync.')])
single(14,'Install a small app','store','This independent Linux collection contains three bundled ARM packages. Apple purchases and iPadOS applications are unsupported.',[
('Choose an app','Open App Store. The collection works offline without a store account. Each app has a short description.'),
('Get and open','Tap Get to install a package, then Open. Look for its icon on Home and in the App Library. This example has all three installed.'),
('Remove it','Tap Remove, then Confirm on the same row. Tap an empty area to cancel. Removal takes the app off Home and the library.')],'DAILY TOOLS')
pair(15,'Use the offline collection',['convert','focus'],[
('Convert and Sketch','Choose distance, temperature or weight. Type a value and tap Swap to reverse units. In Sketch, pick a color and draw. Undo removes a stroke. Drawings last for this session.'),
('Focus','Choose 5, 10, 25 or 45 minutes. Tap Start, then Pause or Reset as needed. Reopen the app to check remaining time. The countdown is silent and does not wake the screen.')])
single(16,'Sign in to Codex','codex','The panel checks whether a local account file exists. Check sign-in asks the CLI for its current login status.',[
('Open the workspace','Tap Codex in the dock, in the top bar or on the Home widget. Connect to Wi-Fi and check the clock first.'),
('Use your own account','Choose Sign in with device code. Follow the terminal instructions in a trusted browser. Keep the code private. Device sign-in must be enabled for your account.'),
('Check the session','Run Check sign-in and press Enter to close the status window. Use Sign out before sharing the tablet. Signing out leaves project files in place.')],'CODEX')
begin(17,'Start a small project','CODEX',True)
img('account',535,170,440)
txt(535,542,'A fresh account',19,'bold',white)
para(535,574,'The packaged terminal shows the actual signed-out state in the isolated ARM desktop. Press Enter to close it. The keyboard icon in the top bar toggles the touch keyboard.',438,17,24,light)
blocks([('1   Start a session','Once signed in, tap New session. The terminal runs as codexmini in /home/mini/Projects. Open Workspace files to inspect your work.'),
        ('2   Try a small request','“Create a plain HTML checklist in one file. Use no external libraries. Show the file you changed.” Review the proposed work and any approval requests.'),
        ('3   Come back later','Use Resume a session for previous conversations. Home minimizes the terminal. Exit Codex when you finish to release its memory.')],w=442,size=18,step=26)
c.showPage()
def cmd(x,y,code,w=440):
    rect(x,y,w,54,'#17203A',10)
    txt(x+17,y+34,code,15,'mono','#E6F0FF',maxw=w-33)
def step(x,y,t,body,w=443):
    txt(x,y,t,21,'bold',navy,maxw=w)
    return para(x,y+32,body,w,17,24)
begin(18,'Install on the P105','MAINTENANCE')
para(43,170,'This package targets the Cascadia Alpine ARMv7 image with labwc. Use a trusted root shell on the tablet. The installer leaves the running desktop in place.',910,19,27)
step(43,264,'1   Prepare a local directory','Transfer cascadia-mini-armv7.tar.gz to the tablet. Use a new empty folder on the data volume. Allow space for the archive, about 101 MiB unpacked, installed files and a backup.')
cmd(43,424,'tar xzf cascadia-mini-armv7.tar.gz')
step(43,526,'2   Run the preflight','This verifies packaged files, runs the CLI version check and renders Calculator off-screen. If any check fails, stop and inspect the error.')
cmd(43,633,'sh install --check')
step(532,264,'3   Install and save the path','The installer creates the codexmini account and copies the desktop files. Record the recovery directory it prints. Existing projects and desktop preferences are preserved.')
cmd(532,424,'sh install')
step(532,526,'4   Test the device kernel','Run the offline workspace check. If it fails, keep Codex task execution off until the kernel supports the restrictions. Leave sandbox settings intact.')
cmd(532,633,'mini-check')
c.showPage()
begin(19,'Check the desktop and restore it','MAINTENANCE')
step(43,197,'Open the desktop','Save your work before the next normal desktop start. Mini starts through labwc autostart. To preview Home in the current session, use the following command from its Terminal.')
cmd(43,337,'/usr/local/bin/mini-start &')
step(43,449,'Verify the physical controls','Check Power, Home, double tap, rotation and both timers. Try a slide, lock again and wait for the panel to darken. Look for continued Wi-Fi, keyboard and volume control. Verify both orientations.')
step(532,197,'If Home is missing','The previous settings tool remains available as cascadia-settings-legacy when it was present before setup. Review the desktop startup log for the first error.')
cmd(532,337,'tail /tmp/cascadia-mini.log')
step(532,449,'Restore the previous files','Use the exact path printed at installation in place of the example below. Apply the change at the next normal desktop start. Restore retains the user, projects, credentials, notes and preferences.')
cmd(532,608,'sh /root/mini-before.XXXXXX/restore')
c.showPage()
begin(20,'What was verified','BUILD NOTES')
step(43,190,'The ARM desktop','The 32-bit client ran with labwc and Waybar under QEMU. Captures show real app views, sample notes and simulated power and network data. The lock images are frames from the ARM renderer. Some hardware indicators are absent.')
step(43,403,'The Codex client','A 512 MiB ARM Linux VM tested a workspace write, blocked writes and a full command round trip using scripted local replies. The ARM Alpine test covered installation and restore. No OpenAI account was used.')
step(532,190,'Still to check on this iPad','Installation, hardware wake and power draw, touchscreen latency, the Cascadia kernel sandbox and live OpenAI sign-in remain unverified. The lock gesture provides no identity check. Keep sensitive material off a shared tablet.')
step(532,403,'Build and privacy','The native desktop is about 75 KiB before shared libraries and artwork. The custom Codex CLI is about 71 MiB on disk and runs on demand. Online Codex can send prompts, file content and tool results to the service.')
url('https://github.com/openai/codex/releases/tag/rust-v0.106.0',43,637,'Codex 0.106.0 source release')
url('https://developers.openai.com/codex/auth/',532,637,'OpenAI device sign-in guide')
url('https://omarchy.org/',43,673,'Omarchy desktop inspiration')
url('https://www.apple.com/os/ipados/',532,673,'iPadOS design reference')
c.showPage()
c.save()
