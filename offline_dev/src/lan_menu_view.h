#pragma once

// The launcher keeps native EDIT/LISTBOX controls and the existing LAN flow.
// Only their surrounding presentation and action buttons are drawn here.
class Menu {
    static constexpr UINT searchDone=WM_APP+19;
    static constexpr int hostPortId=3301,hostId=3302,addressId=3303,joinId=3304,
        searchPortId=3305,searchId=3306,hostsId=3307,statusId=3308,
        homeId=3310,networkId=3311,helpId=3312,minimizeId=3401,maximizeId=3402,closeId=3403,cancelId=IDCANCEL;
    static constexpr int contentTop=56;
    HWND window=nullptr;
    HFONT bodyFont=nullptr;
    ULONG_PTR graphicsToken=0;
    IStream* artStream=nullptr,*logoStream=nullptr;
    Gdiplus::Image* banner=nullptr,*logo=nullptr;
    MenuSelection selected;
    bool accepted=false,error=false,searching=false,controlsReady=false;
    int scale=96,clientWidth=1160,clientHeight=790;
    std::atomic<bool> cancelled{false};
    std::thread worker;
    std::mutex resultsMutex;
    std::vector<std::wstring> results;
    int px(int value) const{return MulDiv(value,scale,96);}
    static Gdiplus::Color ink(){return Gdiplus::Color(255,30,35,42);}
    static Gdiplus::Color white(){return Gdiplus::Color(255,255,255,255);}
    static Gdiplus::Color muted(){return Gdiplus::Color(255,101,110,120);}
    static Gdiplus::Color blue(){return Gdiplus::Color(255,0,100,202);}
    static Gdiplus::Color line(){return Gdiplus::Color(255,226,229,234);}
    void label(Gdiplus::Graphics& g,const wchar_t* value,float x,float y,float width,float height,int size,
               Gdiplus::Color color=ink(),bool bold=false) const {
        Gdiplus::Font font(L"Microsoft YaHei UI",(Gdiplus::REAL)px(size),bold?Gdiplus::FontStyleBold:Gdiplus::FontStyleRegular,Gdiplus::UnitPixel);
        Gdiplus::SolidBrush brush(color);Gdiplus::StringFormat format;
        format.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);format.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
        format.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        g.DrawString(value,-1,&font,Gdiplus::RectF(x,y,width,height),&format,&brush);
    }
    static void rounded(Gdiplus::Graphics& g,Gdiplus::RectF rect,float radius,Gdiplus::Color fill,bool border=false) {
        Gdiplus::GraphicsPath path;float diameter=radius*2;
        path.AddArc(rect.X,rect.Y,diameter,diameter,180,90);
        path.AddArc(rect.GetRight()-diameter,rect.Y,diameter,diameter,270,90);
        path.AddArc(rect.GetRight()-diameter,rect.GetBottom()-diameter,diameter,diameter,0,90);
        path.AddArc(rect.X,rect.GetBottom()-diameter,diameter,diameter,90,90);path.CloseFigure();
        Gdiplus::SolidBrush brush(fill);g.FillPath(&brush,&path);
        if(border){Gdiplus::Pen pen(line(),1);g.DrawPath(&pen,&path);}
    }
    void icon(Gdiplus::Graphics& g,int kind,float x,float y,int size,Gdiplus::Color color) const {
        Gdiplus::Pen pen(color,(Gdiplus::REAL)px(1));pen.SetStartCap(Gdiplus::LineCapRound);pen.SetEndCap(Gdiplus::LineCapRound);
        float s=(float)px(size),cx=x+s/2,cy=y+s/2;
        if(kind==homeId){
            Gdiplus::PointF roof[]={{x+2,cy},{cx,y+2},{x+s-2,cy}};g.DrawLines(&pen,roof,3);
            g.DrawLine(&pen,x+4,cy,x+4,y+s-2);g.DrawLine(&pen,x+4,y+s-2,x+s-4,y+s-2);g.DrawLine(&pen,x+s-4,y+s-2,x+s-4,cy);
            g.DrawRectangle(&pen,cx-2,y+s-8,4.0f,6.0f);
        }else if(kind==joinId){
            Gdiplus::PointF arrow[]={{x+3,y+2},{x+s-3,cy},{x+3,y+s-2},{x+3,y+2}};g.DrawLines(&pen,arrow,4);
        }else if(kind==hostId){
            g.DrawEllipse(&pen,x+1,y+3,s-2,s-6);g.DrawLine(&pen,x+5,cy-2,x+5,cy+2);g.DrawLine(&pen,x+3,cy,x+7,cy);
            g.DrawEllipse(&pen,x+s-7,cy-1,2.0f,2.0f);
        }else if(kind==searchId){
            g.DrawEllipse(&pen,x+2,y+2,s-7,s-7);g.DrawLine(&pen,x+s-7,y+s-7,x+s-2,y+s-2);
        }else if(kind==helpId){
            g.DrawEllipse(&pen,x+1,y+1,s-2,s-2);g.DrawLine(&pen,cx,cy-1,cx,y+s-5);g.DrawEllipse(&pen,cx-.5f,y+4,1.0f,1.0f);
        }else{
            g.DrawEllipse(&pen,x+1,y+1,s-2,s-2);g.DrawEllipse(&pen,x+s*.30f,y+1,s*.40f,s-2);
            g.DrawLine(&pen,x+1,cy,x+s-1,cy);g.DrawLine(&pen,x+3,cy-s*.22f,x+s-3,cy-s*.22f);
        }
    }
    static LRESULT CALLBACK buttonProcedure(HWND hwnd,UINT message,WPARAM wp,LPARAM lp) {
        auto original=(WNDPROC)GetPropW(hwnd,L"PatrixMenuButtonProc");
        if(message==WM_MOUSEMOVE && !GetPropW(hwnd,L"PatrixMenuHot")){
            SetPropW(hwnd,L"PatrixMenuHot",(HANDLE)1);TRACKMOUSEEVENT event={sizeof(event),TME_LEAVE,hwnd,0};TrackMouseEvent(&event);InvalidateRect(hwnd,nullptr,FALSE);
        }
        if(message==WM_MOUSELEAVE){RemovePropW(hwnd,L"PatrixMenuHot");InvalidateRect(hwnd,nullptr,FALSE);}
        if(message==WM_NCDESTROY){RemovePropW(hwnd,L"PatrixMenuHot");RemovePropW(hwnd,L"PatrixMenuButtonProc");}
        return CallWindowProcW(original,hwnd,message,wp,lp);
    }
    HWND control(const wchar_t* type,const wchar_t* title,DWORD style,int id) {
        HWND child=CreateWindowExW(0,type,title,WS_CHILD|WS_VISIBLE|style,0,0,1,1,window,(HMENU)(INT_PTR)id,GetModuleHandleW(nullptr),nullptr);
        SendMessageW(child,WM_SETFONT,(WPARAM)bodyFont,TRUE);
        if(!wcscmp(type,L"BUTTON")){
            auto original=(WNDPROC)SetWindowLongPtrW(child,GWLP_WNDPROC,(LONG_PTR)buttonProcedure);
            SetPropW(child,L"PatrixMenuButtonProc",(HANDLE)original);
        }
        return child;
    }
    void place(int id,int x,int y,int width,int height) const {
        bool header=id==homeId || id==networkId || id==helpId || id==minimizeId || id==maximizeId || id==closeId;
        SetWindowPos(GetDlgItem(window,id),nullptr,px(x),px(y+(header?0:contentTop)),px(width),px(height),SWP_NOZORDER|SWP_NOACTIVATE);
    }
    std::wstring text(int id) const {wchar_t value[128]={};GetWindowTextW(GetDlgItem(window,id),value,_countof(value));return value;}
    void status(const wchar_t* message,bool failed=false) {
        error=failed;SetWindowTextW(GetDlgItem(window,statusId),message);InvalidateRect(GetDlgItem(window,statusId),nullptr,TRUE);
    }
    void updateButtons() {
        if(!controlsReady)return;
        unsigned port=0;EnableWindow(GetDlgItem(window,hostId),menuPort(text(hostPortId).c_str(),port));
        EnableWindow(GetDlgItem(window,joinId),menuEndpoint(text(addressId)));
        EnableWindow(GetDlgItem(window,searchId),!searching && menuPort(text(searchPortId).c_str(),port));
        for(int id:{hostId,joinId,searchId})InvalidateRect(GetDlgItem(window,id),nullptr,FALSE);
    }
    void layout() {
        if(!controlsReady)return;
        int left=32,width=clientWidth-left-32,half=(width-16)/2,footer=clientHeight-contentTop-50;
        place(homeId,32,39,110,34);place(networkId,153,39,126,34);place(helpId,290,39,110,34);
        place(minimizeId,clientWidth-138,1,46,30);place(maximizeId,clientWidth-92,1,46,30);place(closeId,clientWidth-46,1,45,30);
        place(addressId,left+122,346,width-342,25);place(joinId,left+width-190,337,168,42);
        place(statusId,left+47,404,width-64,25);
        place(hostPortId,left+61,603,77,25);place(hostId,left+half-206,594,186,42);
        int right=left+half+16;
        place(searchPortId,right+89,544,74,25);place(searchId,right+half-143,537,122,38);
        place(hostsId,right+20,584,half-40,69);
        place(cancelId,left+width-94,footer,94,34);
        InvalidateRect(window,nullptr,FALSE);
    }
    void createControls() {
        LOGFONTW font={};font.lfHeight=-px(13);wcscpy_s(font.lfFaceName,L"Microsoft YaHei UI");bodyFont=CreateFontIndirectW(&font);
        control(L"BUTTON",L"本地游戏",WS_TABSTOP|BS_OWNERDRAW,homeId);
        control(L"BUTTON",L"局域网联机",WS_TABSTOP|BS_OWNERDRAW,networkId);
        control(L"BUTTON",L"联机说明",WS_TABSTOP|BS_OWNERDRAW,helpId);
        control(L"BUTTON",L"最小化",BS_OWNERDRAW,minimizeId);
        control(L"BUTTON",L"最大化",BS_OWNERDRAW,maximizeId);
        control(L"BUTTON",L"关闭窗口",BS_OWNERDRAW,closeId);
        control(L"EDIT",L"31415",WS_TABSTOP|ES_NUMBER,hostPortId);SendDlgItemMessageW(window,hostPortId,EM_SETLIMITTEXT,5,0);
        control(L"BUTTON",L"创建并进入",WS_TABSTOP|BS_OWNERDRAW,hostId);
        control(L"EDIT",L"",WS_TABSTOP|ES_AUTOHSCROLL,addressId);SendDlgItemMessageW(window,addressId,EM_SETLIMITTEXT,64,0);
        SendDlgItemMessageW(window,addressId,0x1501,TRUE,(LPARAM)L"例如 192.168.1.10:31415");
        control(L"BUTTON",L"连接大厅",WS_TABSTOP|BS_OWNERDRAW,joinId);
        control(L"EDIT",L"31415",WS_TABSTOP|ES_NUMBER,searchPortId);SendDlgItemMessageW(window,searchPortId,EM_SETLIMITTEXT,5,0);
        control(L"BUTTON",L"搜索大厅",WS_TABSTOP|BS_OWNERDRAW,searchId);
        control(L"LISTBOX",L"",WS_TABSTOP|WS_VSCROLL|LBS_NOTIFY|LBS_NOINTEGRALHEIGHT|LBS_OWNERDRAWFIXED|LBS_HASSTRINGS,hostsId);
        SendDlgItemMessageW(window,hostsId,LB_SETITEMHEIGHT,0,px(30));
        control(L"STATIC",L"输入大厅地址，或在下方搜索并选择大厅。",SS_LEFT,statusId);
        control(L"BUTTON",L"关闭",WS_TABSTOP|BS_OWNERDRAW,cancelId);
        controlsReady=true;layout();updateButtons();SetFocus(GetDlgItem(window,addressId));
    }
    void paint(HDC dc) {
        Gdiplus::Graphics g(dc);g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
        g.Clear(white());
        Gdiplus::Pen divider(line(),1);
        g.DrawRectangle(&divider,.5f,.5f,(float)px(clientWidth)-1,(float)px(clientHeight)-1);
        label(g,L"Patrix Reborn Launcher",(float)px(16),0,(float)px(clientWidth-170),(float)px(32),11,muted());
        g.DrawLine(&divider,(float)px(32),(float)px(75),(float)px(clientWidth-32),(float)px(75));
        g.TranslateTransform(0,(Gdiplus::REAL)px(contentTop));
        float left=(float)px(32),width=(float)px(clientWidth-64),half=(width-px(16))/2,right=left+half+px(16);
        label(g,L"局域网大厅",left,(float)px(30),width,(float)px(37),28,ink(),true);
        label(g,L"熟悉的游戏，和朋友一起开始。",left,(float)px(71),width,(float)px(24),13,muted());
        rounded(g,{left,(float)px(112),width,(float)px(366)},(float)px(7),white(),true);
        if(banner){
            Gdiplus::GraphicsPath clip;float r=(float)px(7),y=(float)px(112),h=(float)px(208);
            clip.AddArc(left,y,r*2,r*2,180,90);clip.AddArc(left+width-r*2,y,r*2,r*2,270,90);
            clip.AddLine(left+width,y+r,left+width,y+h);clip.AddLine(left+width,y+h,left,y+h);clip.CloseFigure();
            auto saved=g.Save();g.SetClip(&clip);g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
            float sourceWidth=(float)banner->GetWidth(),sourceHeight=(float)banner->GetHeight();
            float sourceX=0,sourceY=0,viewRatio=width/h;
            if(sourceWidth/sourceHeight>viewRatio){sourceX=sourceWidth-sourceHeight*viewRatio;sourceWidth-=sourceX;}
            else{float croppedHeight=sourceWidth/viewRatio;sourceY=(sourceHeight-croppedHeight)/2;sourceHeight=croppedHeight;}
            g.DrawImage(banner,Gdiplus::RectF(left,y,width,h),sourceX,sourceY,sourceWidth,sourceHeight,Gdiplus::UnitPixel);g.Restore(saved);
        }
        if(logo){
            float height=(float)px(176),logoWidth=height*logo->GetWidth()/logo->GetHeight();
            auto saved=g.Save();g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
            g.DrawImage(logo,Gdiplus::RectF(left+px(26),(float)px(128),logoWidth,height));g.Restore(saved);
        }
        icon(g,networkId,left+px(23),(float)px(348),18,muted());
        label(g,L"大厅地址",left+px(48),(float)px(341),(float)px(70),(float)px(32),13,muted());
        rounded(g,{left+px(118),(float)px(337),width-px(334),(float)px(42)},(float)px(4),white(),true);
        g.DrawLine(&divider,left,(float)px(394),left+width,(float)px(394));
        icon(g,helpId,left+px(23),(float)px(407),16,muted());
        g.DrawLine(&divider,left,(float)px(442),left+width,(float)px(442));
        icon(g,networkId,left+px(23),(float)px(453),16,muted());
        label(g,L"局域网大厅",left+px(46),(float)px(447),(float)px(180),(float)px(29),12,muted());
        label(g,L"每台电脑保存自己的账号与奖励",left+width-px(287),(float)px(447),(float)px(269),(float)px(29),12,muted());
        label(g,L"大厅连接",left,(float)px(490),width,(float)px(28),16,ink(),true);
        rounded(g,{left,(float)px(528),half,(float)px(140)},(float)px(6),white(),true);
        rounded(g,{right,(float)px(528),half,(float)px(140)},(float)px(6),white(),true);
        icon(g,hostId,left+px(20),(float)px(550),20,muted());
        label(g,L"创建大厅",left+px(52),(float)px(540),half-px(70),(float)px(28),15,ink(),true);
        label(g,L"创建大厅后，朋友可搜索或使用你的 IPv4 连接。",left+px(20),(float)px(574),half-px(40),(float)px(22),12,muted());
        label(g,L"端口",left+px(20),(float)px(598),(float)px(42),(float)px(31),12,muted());
        rounded(g,{left+px(57),(float)px(594),(float)px(85),(float)px(42)},(float)px(4),white(),true);
        label(g,L"默认端口 31415",left+px(20),(float)px(641),half-px(40),(float)px(20),11,muted());
        label(g,L"搜索大厅",right+px(20),(float)px(540),(float)px(80),(float)px(30),15,ink(),true);
        rounded(g,{right+px(85),(float)px(537),(float)px(82),(float)px(38)},(float)px(4),white(),true);
        if(SendDlgItemMessageW(window,hostsId,LB_GETCOUNT,0,0)==0){
            label(g,searching?L"正在查找同一网络中的大厅…":L"点击“搜索大厅”，查找同一网络中的大厅。",right+px(24),(float)px(609),half-px(48),(float)px(25),12,muted());
        }
        label(g,L"和朋友连接同一 Wi-Fi、路由器或电脑热点。",left,(float)px(clientHeight-contentTop-49),width-px(115),(float)px(30),12,muted());
    }
    void drawControl(const DRAWITEMSTRUCT& item) {
        Gdiplus::Graphics g(item.hDC);g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
        float w=(float)(item.rcItem.right-item.rcItem.left),h=(float)(item.rcItem.bottom-item.rcItem.top);
        if(item.CtlID==hostsId){
            bool chosen=(item.itemState&ODS_SELECTED)!=0;
            Gdiplus::SolidBrush fill(chosen?Gdiplus::Color(255,235,244,255):white());g.FillRectangle(&fill,item.rcItem.left,item.rcItem.top,(int)w,(int)h);
            if(item.itemID!=(UINT)-1){wchar_t endpoint[128]={};SendMessageW(item.hwndItem,LB_GETTEXT,item.itemID,(LPARAM)endpoint);
                label(g,endpoint,(float)item.rcItem.left+px(8),(float)item.rcItem.top,w-px(16),h,13,chosen?blue():ink());}
            if(item.itemState&ODS_FOCUS){RECT focus=item.rcItem;InflateRect(&focus,-2,-2);DrawFocusRect(item.hDC,&focus);}return;
        }
        bool tab=item.CtlID==homeId || item.CtlID==networkId || item.CtlID==helpId;
        bool caption=item.CtlID==minimizeId || item.CtlID==maximizeId || item.CtlID==closeId;
        Gdiplus::SolidBrush surface(white());g.FillRectangle(&surface,0.0f,0.0f,w,h);
        bool disabled=(item.itemState&ODS_DISABLED)!=0,pressed=(item.itemState&ODS_SELECTED)!=0,hot=GetPropW(item.hwndItem,L"PatrixMenuHot")!=nullptr;
        bool primary=item.CtlID==joinId;
        auto background=disabled?Gdiplus::Color(255,241,243,245):primary?pressed?Gdiplus::Color(255,0,73,157):hot?Gdiplus::Color(255,0,88,184):blue():hot?Gdiplus::Color(255,242,246,250):white();
        if(tab || caption)background=hot?Gdiplus::Color(255,244,246,248):white();
        if(caption && item.CtlID==closeId && (hot || pressed))background=Gdiplus::Color(255,211,41,49);
        rounded(g,{.5f,.5f,w-1,h-1},(float)px(4),background,!primary && !tab && !caption);
        auto foreground=disabled?Gdiplus::Color(255,143,151,161):primary || (caption && item.CtlID==closeId && (hot || pressed))?white():tab && item.CtlID==networkId?blue():ink();
        if(caption){
            float cx=w/2,cy=h/2,s=(float)px(5);Gdiplus::Pen pen(foreground,(Gdiplus::REAL)px(1));
            if(item.CtlID==minimizeId)g.DrawLine(&pen,cx-s,cy,cx+s,cy);
            else if(item.CtlID==maximizeId){
                if(IsZoomed(window)){g.DrawRectangle(&pen,cx-s+2,cy-s,2*s-2,2*s-2);g.DrawRectangle(&pen,cx-s,cy-s+2,2*s-2,2*s-2);}
                else g.DrawRectangle(&pen,cx-s,cy-s,2*s,2*s);
            }else{g.DrawLine(&pen,cx-s,cy-s,cx+s,cy+s);g.DrawLine(&pen,cx+s,cy-s,cx-s,cy+s);}
        }
        else{
            wchar_t value[128]={};GetWindowTextW(item.hwndItem,value,_countof(value));
            int glyph=item.CtlID==cancelId?0:16;
            if(glyph)icon(g,item.CtlID,(float)px(14),(h-px(glyph))/2,glyph,foreground);
            label(g,value,(float)px(glyph?40:15),0,w-px(glyph?48:24),h,13,foreground,primary);
            if(tab && item.CtlID==networkId){Gdiplus::Pen selectedPen(blue(),(Gdiplus::REAL)px(2));g.DrawLine(&selectedPen,(float)px(10),h-px(1),w-px(10),h-px(1));}
        }
        if(item.itemState&ODS_FOCUS){RECT focus=item.rcItem;InflateRect(&focus,-px(4),-px(4));DrawFocusRect(item.hDC,&focus);}
    }
    void search() {
        unsigned port=0;if(searching || !menuPort(text(searchPortId).c_str(),port))return;
        if(worker.joinable())worker.join();searching=true;SendDlgItemMessageW(window,hostsId,LB_RESETCONTENT,0,0);
        ShowWindow(GetDlgItem(window,hostsId),SW_HIDE);status(L"正在搜索大厅…");updateButtons();InvalidateRect(window,nullptr,FALSE);
        worker=std::thread([this,port]{auto found=discoverMenuHosts(port,cancelled);
            {std::lock_guard<std::mutex> lock(resultsMutex);results=std::move(found);}if(!cancelled)PostMessageW(window,searchDone,0,0);});
    }
    void finishSearch() {
        if(worker.joinable())worker.join();searching=false;std::lock_guard<std::mutex> lock(resultsMutex);
        for(const auto& endpoint:results)SendDlgItemMessageW(window,hostsId,LB_ADDSTRING,0,(LPARAM)endpoint.c_str());
        ShowWindow(GetDlgItem(window,hostsId),results.empty()?SW_HIDE:SW_SHOW);
        status(results.empty()?L"未找到大厅。请确认朋友已创建大厅，或输入对方的 IPv4:端口。":L"已找到大厅。选择地址后，点击“连接大厅”。");updateButtons();InvalidateRect(window,nullptr,FALSE);
    }
    void chooseHost() {
        LRESULT index=SendDlgItemMessageW(window,hostsId,LB_GETCURSEL,0,0);if(index==LB_ERR)return;
        wchar_t endpoint[128]={};SendDlgItemMessageW(window,hostsId,LB_GETTEXT,index,(LPARAM)endpoint);SetWindowTextW(GetDlgItem(window,addressId),endpoint);updateButtons();
    }
    void close(){cancelled=true;if(worker.joinable())worker.join();DestroyWindow(window);}
    static LRESULT CALLBACK procedure(HWND hwnd,UINT message,WPARAM wp,LPARAM lp) {
        Menu* self=(Menu*)GetWindowLongPtrW(hwnd,GWLP_USERDATA);
        if(message==WM_NCCREATE){self=(Menu*)((CREATESTRUCTW*)lp)->lpCreateParams;self->window=hwnd;SetWindowLongPtrW(hwnd,GWLP_USERDATA,(LONG_PTR)self);}
        if(!self)return DefWindowProcW(hwnd,message,wp,lp);
        if(message==WM_NCCALCSIZE){
            if(IsZoomed(hwnd)){
                MONITORINFO monitor={sizeof(monitor)};
                if(GetMonitorInfoW(MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST),&monitor)){
                    // Keep the visible client within the work area while Windows clips resize borders.
                    RECT visible={};if(IntersectRect(&visible,(RECT*)lp,&monitor.rcWork))*(RECT*)lp=visible;
                }
            }return 0;
        }
        if(message==WM_NCPAINT)return 0;
        if(message==WM_NCACTIVATE)return TRUE;
        if(message==WM_NCHITTEST){
            POINT point={(SHORT)LOWORD(lp),(SHORT)HIWORD(lp)};ScreenToClient(hwnd,&point);
            RECT client={};GetClientRect(hwnd,&client);int grip=self->px(6);
            if(!IsZoomed(hwnd)){
                bool left=point.x<grip,right=point.x>=client.right-grip,top=point.y<grip,bottom=point.y>=client.bottom-grip;
                if(top)return left?HTTOPLEFT:right?HTTOPRIGHT:HTTOP;
                if(bottom)return left?HTBOTTOMLEFT:right?HTBOTTOMRIGHT:HTBOTTOM;
                if(left)return HTLEFT;if(right)return HTRIGHT;
            }
            return point.y<self->px(32) && point.x<client.right-self->px(138)?HTCAPTION:HTCLIENT;
        }
        if(message==WM_CREATE){self->createControls();ShowWindow(GetDlgItem(hwnd,hostsId),SW_HIDE);return 0;}
        if(message==WM_SIZE){
            if(wp==SIZE_MINIMIZED)return 0;
            RECT client={};GetClientRect(hwnd,&client);
            self->clientWidth=MulDiv(client.right,96,self->scale);self->clientHeight=MulDiv(client.bottom,96,self->scale);self->layout();return 0;
        }
        if(message==WM_GETMINMAXINFO){
            DefWindowProcW(hwnd,message,wp,lp);auto info=(MINMAXINFO*)lp;
            info->ptMinTrackSize={self->px(970),self->px(790)};
            MONITORINFO monitor={sizeof(monitor)};
            if(GetMonitorInfoW(MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST),&monitor)){
                info->ptMaxPosition={monitor.rcWork.left-monitor.rcMonitor.left,monitor.rcWork.top-monitor.rcMonitor.top};
                info->ptMaxSize={monitor.rcWork.right-monitor.rcWork.left,monitor.rcWork.bottom-monitor.rcWork.top};
            }return 0;
        }
        if(message==WM_ERASEBKGND)return 1;
        if(message==WM_PAINT){PAINTSTRUCT paint={};HDC dc=BeginPaint(hwnd,&paint);self->paint(dc);EndPaint(hwnd,&paint);return 0;}
        if(message==WM_PRINTCLIENT){self->paint((HDC)wp);return 0;}
        if(message==WM_DRAWITEM){self->drawControl(*(DRAWITEMSTRUCT*)lp);return TRUE;}
        if(message==WM_MEASUREITEM){((MEASUREITEMSTRUCT*)lp)->itemHeight=self->px(30);return TRUE;}
        if(message==DM_GETDEFID){HWND focus=GetFocus();int id=focus?GetDlgCtrlID(focus):0;
            int action=id==hostPortId || id==hostId?hostId:id==searchPortId || id==searchId?searchId:joinId;return MAKELONG(action,DC_HASDEFID);}
        if(message==searchDone){self->finishSearch();return 0;}
        if(message==WM_CTLCOLOREDIT || message==WM_CTLCOLORLISTBOX || message==WM_CTLCOLORSTATIC){
            SetTextColor((HDC)wp,message==WM_CTLCOLORSTATIC?(self->error?RGB(158,42,42):RGB(101,110,120)):RGB(30,35,42));SetBkColor((HDC)wp,RGB(255,255,255));return (LRESULT)GetStockObject(WHITE_BRUSH);}
        if(message==WM_COMMAND){int id=LOWORD(wp),event=HIWORD(wp);
            if(event==EN_CHANGE){self->updateButtons();return 0;}
            if(id==minimizeId){ShowWindow(hwnd,SW_MINIMIZE);return 0;}
            if(id==maximizeId){ShowWindow(hwnd,IsZoomed(hwnd)?SW_RESTORE:SW_MAXIMIZE);return 0;}
            if(id==closeId){self->close();return 0;}
            if(id==cancelId){self->close();return 0;}
            if(id==homeId){self->selected.offline=true;self->accepted=true;self->close();return 0;}
            if(id==networkId){SetFocus(GetDlgItem(hwnd,addressId));return 0;}
            if(id==helpId){self->status(L"先连接同一局域网大厅，再在游戏内创建或加入房间。搜索不到时可输入大厅 IPv4:端口。");return 0;}
            if(id==searchId){self->search();return 0;}
            if(id==hostsId && (event==LBN_SELCHANGE || event==LBN_DBLCLK)){self->chooseHost();return 0;}
            if(id==hostId){unsigned port=0;if(!menuPort(self->text(hostPortId).c_str(),port)){self->status(L"端口应为 1 到 65535。",true);return 0;}
                self->selected.host=true;self->selected.port=port;self->accepted=true;self->close();return 0;}
            if(id==joinId){auto endpoint=self->text(addressId);if(!menuEndpoint(endpoint)){self->status(L"请输入完整大厅地址，例如 192.168.1.10:31415。",true);return 0;}
                self->selected.endpoint=endpoint;self->accepted=true;self->close();return 0;}
        }
        if(message==WM_CLOSE){self->close();return 0;}
        if(message==WM_DESTROY){PostQuitMessage(0);return 0;}
        return DefWindowProcW(hwnd,message,wp,lp);
    }
public:
    bool show(HINSTANCE instance,MenuSelection& result) {
        auto dpi=(UINT(WINAPI*)())GetProcAddress(GetModuleHandleW(L"user32.dll"),"GetDpiForSystem");scale=dpi?(int)dpi():96;
        Gdiplus::GdiplusStartupInput startup;Gdiplus::GdiplusStartup(&graphicsToken,&startup,nullptr);
        auto loadArt=[instance](int id,IStream*& stream)->Gdiplus::Image* {
            HRSRC resource=FindResourceW(instance,MAKEINTRESOURCEW(id),RT_RCDATA);if(!resource)return nullptr;
            DWORD size=SizeofResource(instance,resource);void* data=LockResource(LoadResource(instance,resource));
            HGLOBAL buffer=GlobalAlloc(GMEM_MOVEABLE,size);if(!buffer)return nullptr;
            void* memory=GlobalLock(buffer);if(!memory){GlobalFree(buffer);return nullptr;}
            memcpy(memory,data,size);GlobalUnlock(buffer);
            if(FAILED(CreateStreamOnHGlobal(buffer,TRUE,&stream))){GlobalFree(buffer);return nullptr;}
            return Gdiplus::Image::FromStream(stream);
        };
        banner=loadArt(302,artStream);logo=loadArt(303,logoStream);
        WNDCLASSW type={};type.lpfnWndProc=procedure;type.hInstance=instance;type.lpszClassName=L"PatrixReborn.LanMenu";
        type.hCursor=LoadCursorW(nullptr,IDC_ARROW);type.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(5));type.hbrBackground=(HBRUSH)GetStockObject(WHITE_BRUSH);RegisterClassW(&type);
        DWORD style=WS_OVERLAPPEDWINDOW;
        HWND created=CreateWindowExW(0,type.lpszClassName,L"Patrix Reborn Launcher",style,CW_USEDEFAULT,CW_USEDEFAULT,px(clientWidth),px(clientHeight),nullptr,nullptr,instance,this);
        if(created){SetWindowPos(created,nullptr,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_FRAMECHANGED);
            ShowWindow(created,SW_SHOW);UpdateWindow(created);MSG message={};while(GetMessageW(&message,nullptr,0,0)>0)if(!IsDialogMessageW(created,&message)){TranslateMessage(&message);DispatchMessageW(&message);}}
        if(banner)delete banner;if(logo)delete logo;if(artStream)artStream->Release();if(logoStream)logoStream->Release();
        if(graphicsToken)Gdiplus::GdiplusShutdown(graphicsToken);if(bodyFont)DeleteObject(bodyFont);
        if(accepted)result=selected;return accepted;
    }
};
