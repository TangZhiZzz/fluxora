#import <Cocoa/Cocoa.h>
#import <ServiceManagement/ServiceManagement.h>

static NSUserDefaults *prefs(void){return NSUserDefaults.standardUserDefaults;}
static NSColor *ink(int i){
 return i ? NSColor.systemOrangeColor : NSColor.systemTealColor;
}
static NSTextField *label(NSView *parent,NSRect frame,NSString *text,CGFloat size){
 NSTextField *field=[NSTextField labelWithString:text];
 field.frame=frame;field.font=[NSFont systemFontOfSize:size weight:NSFontWeightMedium];
 [parent addSubview:field];return field;
}
@interface FlowPlot:NSView
@property NSArray<NSArray<NSNumber *> *> *points;
@property NSString *summary;
@end
@implementation FlowPlot
-(void)drawRect:(NSRect)dirty{
 CGFloat w=self.bounds.size.width-36,h=84;
 double peak=1;
 for(NSArray *v in self.points)for(NSNumber *n in v)peak=MAX(peak,n.doubleValue);
 [NSColor.separatorColor setStroke];
 for(int i=0;i<4;i++)[NSBezierPath strokeLineFromPoint:NSMakePoint(18,26+i*h/3) toPoint:NSMakePoint(18+w,26+i*h/3)];
 for(int i=0;i<2;i++){
 NSBezierPath *path=[NSBezierPath bezierPath];path.lineWidth=2;path.lineJoinStyle=NSLineJoinStyleRound;
 NSInteger j=0;
 for(NSArray *v in self.points){
 NSPoint pt=NSMakePoint(18+w*(60-self.points.count+j)/59.,26+h*[v[i] doubleValue]/peak);
 if(j++) [path lineToPoint:pt];else [path moveToPoint:pt];
 }
 [ink(i) setStroke];[path stroke];
 }
 NSDictionary *small=@{NSFontAttributeName:[NSFont systemFontOfSize:11],NSForegroundColorAttributeName:NSColor.secondaryLabelColor};
 [@"−60 秒" drawAtPoint:NSMakePoint(18,5) withAttributes:small];
 [@"现在" drawAtPoint:NSMakePoint(w-6,5) withAttributes:small];
 NSArray *titles=[self.summary componentsSeparatedByString:@"\n"];
 for(int i=0;i<MIN(2,titles.count);i++)[titles[i] drawAtPoint:NSMakePoint(18+i*w/2,122) withAttributes:@{NSFontAttributeName:[NSFont monospacedDigitSystemFontOfSize:13 weight:NSFontWeightSemibold],NSForegroundColorAttributeName:ink(i)}];
}
@end

@interface FlowUI:NSObject<NSTableViewDataSource,NSTableViewDelegate>
@property NSWindow *settings,*apps;
@property FlowPlot *plot;
@property NSArray *rows;
@property NSTableView *table;
@property NSTextField *hint;
@property NSButton *login;
@end
static FlowUI *ui;
static NSWindow *window(NSString *title,int w,int h){
 NSWindow *win=[[NSWindow alloc] initWithContentRect:NSMakeRect(0,0,w,h) styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable|NSWindowStyleMaskMiniaturizable backing:NSBackingStoreBuffered defer:NO];
 win.releasedWhenClosed=NO;win.title=title;[win center];return win;
}
@implementation FlowUI
-(void)loginState{
 SMAppServiceStatus status=SMAppService.mainAppService.status;
 self.login.state=status==SMAppServiceStatusEnabled||status==SMAppServiceStatusRequiresApproval;
 self.hint.stringValue=status==SMAppServiceStatusRequiresApproval?@"请在系统设置 → 通用 → 登录项中允许流速。":@"建议先将流速移至「应用程序」文件夹。";
}
-(void)change:(NSButton *)sender{
 if(sender==self.login){
 NSError *error=nil;
 if(sender.state)[SMAppService.mainAppService registerAndReturnError:&error];
 else [SMAppService.mainAppService unregisterAndReturnError:&error];
 [self loginState];if(error)self.hint.stringValue=error.localizedDescription;
 }else [prefs() setBool:sender.state forKey:sender.identifier];
}
-(void)preferences{
 self.settings=window(@"流速设置",392,300);
 NSView *v=self.settings.contentView;
 label(v,NSMakeRect(24,250,300,24),@"显示与启动",16);
 NSArray *keys=@[@"bits",@"single",@"mono",@"pauseApps",@"login"];
 NSArray *names=@[@"使用 Mbps 显示网速",@"上传和下载并排显示",@"使用系统文字颜色",@"暂停应用流量统计并清空记录",@"登录 Mac 时自动启动"];
 for(int i=0;i<5;i++){
 NSButton *b=[NSButton checkboxWithTitle:names[i] target:self action:@selector(change:)];
 b.identifier=keys[i];b.frame=NSMakeRect(24,217-i*36,345,24);b.state=[prefs() boolForKey:keys[i]];
 [v addSubview:b];if(i==4)self.login=b;
 }
 self.hint=label(v,NSMakeRect(27,10,348,52),@"",12);
 self.hint.textColor=NSColor.secondaryLabelColor;self.hint.maximumNumberOfLines=3;self.hint.lineBreakMode=NSLineBreakByWordWrapping;
 [self loginState];
}
-(NSInteger)numberOfRowsInTableView:(NSTableView *)tableView{return self.rows.count;}
-(NSView *)tableView:(NSTableView *)tableView viewForTableColumn:(NSTableColumn *)column row:(NSInteger)row{
 NSInteger i=column.identifier.integerValue;
 NSString *text=self.rows[row][i];
 NSTextField *f=[NSTextField labelWithString:text];f.toolTip=text;
 f.font=[NSFont monospacedDigitSystemFontOfSize:12 weight:NSFontWeightMedium];
 if(i==1||i==2)f.textColor=ink((int)i-1);
 return f;
}
-(void)traffic{
 self.apps=window(@"应用流量",700,430);
 NSView *v=self.apps.contentView;
 label(v,NSMakeRect(18,390,670,22),@"全系统 · 按进程名合并 · 按当前流量排序 · 约每 3 秒更新",13);
 NSScrollView *scroll=[[NSScrollView alloc]initWithFrame:NSMakeRect(14,40,672,340)];
 scroll.hasVerticalScroller=YES;
 self.table=[[NSTableView alloc]initWithFrame:scroll.bounds];
 NSArray *names=@[@"应用 / 进程",@"↓ 下载",@"↑ 上传",@"累计下载",@"累计上传"];
 for(int i=0;i<5;i++){
 NSTableColumn *col=[[NSTableColumn alloc]initWithIdentifier:@(i).stringValue];
 col.title=names[i];col.width=i?107:196;[self.table addTableColumn:col];
 }
 self.table.delegate=self;self.table.dataSource=self;self.table.rowHeight=24;self.table.usesAlternatingRowBackgroundColors=YES;
 scroll.documentView=self.table;[v addSubview:scroll];
 label(v,NSMakeRect(18,9,670,21),@"仅统计运行期间采样到的增量，短时进程可能漏计。网卡筛选不影响此表。",12);
}
@end

// 让鼠标事件落到状态栏按钮，避免文字挡住菜单。
@interface RateLabel:NSTextField
@end
@implementation RateLabel
-(NSView *)hitTest:(NSPoint)point{return nil;}
@end
void setupUI(NSStatusItem *item){
 ui=[FlowUI new];
 ui.plot=[[FlowPlot alloc]initWithFrame:NSMakeRect(0,0,330,152)];
 [ui preferences];[ui traffic];
 for(int i=0;i<2;i++){
 RateLabel *f=[RateLabel labelWithString:@""];[item.button addSubview:f];
 f.tag=100+i;f.alignment=NSTextAlignmentCenter;f.drawsBackground=NO;
 }
}
void showPanel(int tag){
 NSWindow *win=tag==9?ui.settings:ui.apps;
 if(tag==9){
 [ui loginState];
 for(NSView *v in win.contentView.subviews)if([v.identifier isEqual:@"bits"])[(NSButton*)v setState:[prefs() boolForKey:@"bits"]];
 }
 [NSApp activateIgnoringOtherApps:YES];[win makeKeyAndOrderFront:nil];
}
void attachPlot(NSMenuItem *row){row.view=ui.plot;}
int options(void){return [prefs() boolForKey:@"bits"]+2*[prefs() boolForKey:@"pauseApps"];}
void toggleBits(void){[prefs() setBool:!(options()&1) forKey:@"bits"];}
void refreshUI(NSStatusItem *item,NSString *title,const double *data,int count,NSString *rows){
 BOOL single=[prefs() boolForKey:@"single"];
 NSArray *parts=[title componentsSeparatedByString:@"\n"];
 CGFloat w=single?190:94;
 item.length=w;
 CGFloat h=MAX(22,item.button.bounds.size.height);
 for(int i=0;i<2;i++){
 NSTextField *f=[item.button viewWithTag:100+i];
 f.stringValue=i<parts.count?parts[i]:@"";
 f.textColor=[prefs() boolForKey:@"mono"]?NSColor.labelColor:ink(i);
 CGFloat size=single?12:MIN(10,h/2-1);
 while(size>8 && [f.stringValue sizeWithAttributes:@{NSFontAttributeName:[NSFont monospacedDigitSystemFontOfSize:size weight:NSFontWeightBold]}].width>92)size-=0.5;
 f.font=[NSFont monospacedDigitSystemFontOfSize:size weight:NSFontWeightBold];
 f.frame=single?NSMakeRect(i*w/2,(h-16)/2,w/2,16):NSMakeRect(0,(1-i)*h/2-1,w,h/2+2);
 }
 item.button.toolTip=[title stringByReplacingOccurrencesOfString:@"\n" withString:@"    "];
 [item.button setAccessibilityLabel:item.button.toolTip];
 NSMutableArray *points=[NSMutableArray array];
 for(int i=0;i<count;i++)[points addObject:@[@(data[2*i]),@(data[2*i+1])]];
 ui.plot.points=points;ui.plot.summary=title;ui.plot.needsDisplay=YES;
 NSMutableArray *entries=[NSMutableArray array];
 for(NSString *line in [rows componentsSeparatedByString:@"\n"]){
 NSArray *fields=[line componentsSeparatedByString:@"\t"];
 if(fields.count==5)[entries addObject:fields];
 }
 if(!entries.count)[entries addObject:@[rows.length?rows:@"等待活跃应用…",@"—",@"—",@"—",@"—"]];
 if(![ui.rows isEqual:entries]){ui.rows=entries;[ui.table reloadData];}
}
void checkUI(NSStatusItem *item){
 NSCAssert([item.button viewWithTag:100] && [item.button viewWithTag:101],@"网速标签未加载");
 NSCAssert(ui.plot.points.count>=3 && ui.settings && ui.table.numberOfRows>0,@"视图未就绪");
 for(int i=0;i<2;i++){
 NSTextField *f=[item.button viewWithTag:100+i];
 NSCAssert(f.intrinsicContentSize.width<=f.frame.size.width && [f hitTest:NSMakePoint(1,1)]==nil,@"状态栏文字异常");
 }
 NSImage *canvas=[[NSImage alloc]initWithSize:ui.plot.bounds.size];[canvas lockFocus];[ui.plot drawRect:ui.plot.bounds];[canvas unlockFocus];
}
