struct Editor : Component, ChangeListener, FileDragAndDropTarget, private Timer, private ListBoxModel {
    Typeface::Ptr montserrat=Typeface::createSystemTypefaceFor(
        RiffboxFonts::MontserratRegular_ttf,RiffboxFonts::MontserratRegular_ttfSize);
    Font uiFont(float height) const { return Font(FontOptions(montserrat).withHeight(height)); }
    static Colour blockColour(const Block& block) {
        int k=block.k;
        return Colour(k==Amp ? 0xffff912e : k==Cab ? 0xffff525b :
            block.isDelay() ? 0xff459bff : k==Pitch ? 0xffffd945 :
            block.isVerb() ? 0xff45dc88 : k==Graphic || k==Parametric ? 0xffb277ff :
            block.drive() || k==Boost ? 0xffff89b5 :
            k==Solid || k==Fet || k==Gate ? 0xffbdcedd :
            k==Input || k==Output ? Colours::lightgrey.getARGB() : 0xff4ed8ff);
    }
    static void drawDial(Graphics& g,Rectangle<float> area,float pos,Colour accent) {
        Graphics::ScopedSaveState save(g);
        auto centre=area.getCentre();
        float scale=jmin(area.getWidth(),area.getHeight())/112.f;
        if (scale<=0) return;
        g.addTransform(AffineTransform::scale(scale).translated(centre.x,centre.y));
        auto disc=[&](float r,Colour top,Colour bottom,float y=0.f) {
            g.setGradientFill(ColourGradient(top,0,y-r,bottom,0,y+r,false));
            g.fillEllipse(-r,y-r,2*r,2*r);
        };
        disc(51,Colour(0xff050609),Colour(0xff35383e));
        const float start=-2.36f, end=2.36f, angle=start+(end-start)*pos;
        auto arc=[&](float stop,Colour colour) {
            if (stop<=start) return;
            Path path;
            path.addCentredArc(0,0,45,45,0,start,stop,true);
            g.setColour(colour);
            g.strokePath(path,PathStrokeType(9,PathStrokeType::curved,PathStrokeType::butt));
        };
        arc(end,Colour(0xff43474e));
        arc(angle,accent);
        for (int i=0;i<6;++i) {
            g.setColour(Colours::black.withAlpha(.12f));
            g.fillEllipse(-40.f, -35.f+i,80.f,80.f);
        }
        disc(40,Colour(0xff101114),Colours::black);
        disc(38,Colour(0xff93959a),Colour(0xff101114));
        disc(33,Colour(0xff232428),Colour(0xff64666b));
        disc(32,Colour(0xff606268),Colour(0xff383a40));
        auto pointer=Line<float>(Point<float>().getPointOnCircumference(19.f,angle),
                                 Point<float>().getPointOnCircumference(35.f,angle));
        g.setColour(Colour(0xff202126));
        g.drawLine(pointer,scale<.5f ? 8.f : 5.f);
        g.setColour(accent);
        g.drawLine(pointer,scale<.5f ? 5.f : 3.f);
    }
    struct IRLevel : Slider {
        void paint(Graphics& g) override {
            drawDial(g,getLocalBounds().toFloat(),float(valueToProportionOfLength(getValue())),
                     findColour(Slider::rotarySliderFillColourId));
        }
    };
    OwnedArray<Slider> levelsOnGrid;
    Slider* selectedLevel=nullptr;
    float levels[2]{-90,-90};
    void timerCallback() override {
        if (tunerPopup.isVisible()) tunerPopup.update(p.tuner.frequency());
        for (int i=0;i<2;++i)
            levels[i]=jmax(levels[i]-1.2f,Decibels::gainToDecibels(p.peaks[i].exchange(0),-90.f));
        if (p.tuner.mode.load()==Tuner::muted) levels[1]=-90;
        repaint(145,0,getWidth()-310,65);
    }
    Processor& p;
    Chain rows;
    struct Grid : Component {
        Editor& owner;
        explicit Grid(Editor& e) : owner(e) {}
        int hovered=-1;
        bool overClose=false;
        void hover(int next,bool close=false) {
            if (next==hovered && overClose==close) return;
            overClose=close;
            if (hovered>=0) repaint(owner.rect(hovered).expanded(9));
            hovered=next;
            if (hovered>=0) repaint(owner.rect(hovered).expanded(9));
        }
        void mouseMove(const MouseEvent& e) override {
            auto point=e.getPosition();
            int i=owner.hit(point);
            hover(i,owner.editable(i) && owner.rows[i] && owner.removeBounds(i).contains(point));
        }
        void mouseEnter(const MouseEvent& e) override { mouseMove(e); }
        void mouseExit(const MouseEvent&) override { hover(-1); }
        void paint(Graphics& g) override { owner.drawGrid(g); }
        void mouseDown(const MouseEvent& e) override { hover(-1); owner.pick(e.getPosition()); }
        void mouseDoubleClick(const MouseEvent& e) override {
            int i=owner.hit(e.getPosition());
            if (i<0 || !owner.rows[i]) return;
            auto& bypass=owner.rows[i]->bypass;
            bypass=!bypass.load();
            owner.refresh(i);
        }
        void mouseDrag(const MouseEvent& e) override {
            if (owner.editable(owner.drag)) {
                owner.showGap(e.getPosition());
                repaint();
            }
        }
        void mouseUp(const MouseEvent& e) override {
            if (e.mouseWasDraggedSinceMouseDown()) owner.drop(e.getPosition());
        }
    } grid{*this};
    // Supersample Montserrat at twice the destination pixel density.
    template<typename Draw>
    static void smooth(Graphics& g,Rectangle<int> area,Draw draw,bool mask=false) {
        if (area.isEmpty() || !g.clipRegionIntersects(area)) return;
        float scale=2.f*jmax(1.f,g.getInternalContext().getPhysicalPixelScaleFactor());
        Image layer(Image::ARGB,roundToInt(area.getWidth()*scale),roundToInt(area.getHeight()*scale),true);
        {
            Graphics hi(layer);
            hi.addTransform(AffineTransform::translation(float(-area.getX()),float(-area.getY())).scaled(scale));
            hi.setFont(g.getCurrentFont());
            draw(hi);
        }
        Graphics::ScopedSaveState save(g);
        g.setImageResamplingQuality(Graphics::highResamplingQuality);
        g.drawImage(layer,area.toFloat(),RectanglePlacement::stretchToFit,mask);
    }
    static void smoothText(Graphics& g,const String& text,Rectangle<int> area,Justification align) {
        smooth(g,area,[&](Graphics& hi){
            hi.setColour(Colours::white);
            hi.drawText(text,area,align);
        },true);
    }
    static void smoothText(Graphics& g,const String& text,int x,int y,int w,int h,Justification align) {
        smoothText(g,text,{x,y,w,h},align);
    }
    static void buttonFace(Graphics& g,Rectangle<float> box,float radius,bool over,bool down) {
        auto layer=[&](float inset,Colour top,Colour bottom) {
            auto area=box.reduced(inset);
            g.setGradientFill(ColourGradient(top,0,area.getY(),bottom,0,area.getBottom(),false));
            if (radius==0) g.fillRect(area);
            else g.fillRoundedRectangle(area,jmax(1.f,radius-inset));
        };
        layer(0,Colour(0xff08090c),Colour(0xff07080b));
        layer(1,Colour(down ? 0xff16181c : 0xff93959a),Colour(down ? 0xff61646b : 0xff191b20));
        layer(2,Colour(down ? 0xff23262b : over ? 0xff696d76 : 0xff50535b),
                Colour(down ? 0xff40434b : over ? 0xff40434b : 0xff303239));
    }
    struct Theme : LookAndFeel_V4 {
        void drawButtonBackground(Graphics& g,Button& b,const Colour&,bool over,bool down) override {
            buttonFace(g,b.getLocalBounds().toFloat(),6,over,down);
        }
        void drawComboBox(Graphics& g,int w,int h,bool down,int x,int y,int aw,int ah,ComboBox& box) override {
            buttonFace(g,{0,0,float(w),float(h)},6,box.isMouseOver(true),down);
            float cx=x+aw*.5f, cy=y+ah*.5f;
            g.setColour(Colours::white);
            g.drawLine(cx-5,cy-2,cx,cy+2,1.5f);
            g.drawLine(cx,cy+2,cx+5,cy-2,1.5f);
        }
        void drawRotarySlider(Graphics& g,int x,int y,int w,int h,float pos,float,float,Slider& slider) override {
            drawDial(g,Rectangle<int>(x,y,w,h).toFloat(),pos,slider.findColour(Slider::rotarySliderFillColourId));
        }
        void drawLabel(Graphics& g,Label& label) override {
            smooth(g,label.getLocalBounds(),[&](Graphics& hi){ LookAndFeel_V4::drawLabel(hi,label); });
        }
        void drawButtonText(Graphics& g,TextButton& b,bool over,bool down) override {
            smooth(g,b.getLocalBounds(),[&](Graphics& hi){ LookAndFeel_V4::drawButtonText(hi,b,over,down); });
        }
        void drawToggleButton(Graphics& g,ToggleButton& b,bool over,bool down) override {
            buttonFace(g,b.getLocalBounds().toFloat(),6,over,down || b.getToggleState());
            drawTickBox(g,b,14,7,18,18,b.getToggleState(),b.isEnabled(),over,down);
            g.setColour(b.getToggleState() ? b.findColour(ToggleButton::tickColourId) : Colours::white);
            g.setFont(FontOptions(15.f));
            smoothText(g,b.getButtonText(),b.getLocalBounds().withTrimmedLeft(38),Justification::centredLeft);
        }
    } theme;
    ComboBox inputMode, quality;
    void updateInputMode() {
        const bool locked=doublerButton.getToggleState();
        inputMode.setEnabled(!locked);
        inputMode.setAlpha(locked ? .45f : 1.f);
    }
    struct ModelToggle : ToggleButton {
        ModelToggle() : ToggleButton("Lite mode") {}
        void paintButton(Graphics& g,bool over,bool down) override {
            auto track=getLocalBounds().toFloat();
            buttonFace(g,track,6,over,down);
            auto full=track.removeFromLeft(track.getWidth()/2);
            auto accent=findColour(ToggleButton::tickColourId);
            g.setGradientFill(ColourGradient(accent.brighter(.22f),0,2,accent.darker(.22f),0,track.getBottom(),false));
            g.fillRoundedRectangle((getToggleState() ? track : full).reduced(3),4);
            g.setFont(FontOptions(15.f));
            auto label=[&](String text,Rectangle<float> area,bool active) {
                g.setColour(active ? Colour(0xff101218) : Colours::white);
                smoothText(g,text,area.toNearestInt(),Justification::centred);
            };
            label("Full",full,!getToggleState());
            label("Lite",track,getToggleState());
        }
    } modelSize;
    Component panel, library;
    Viewport drawer;
    struct MenuButton : TextButton {
        MenuButton() : TextButton("Component library") {}
        void paintButton(Graphics& g,bool over,bool down) override {
            buttonFace(g,getLocalBounds().toFloat(),6,over,down);
            g.setColour(over ? findColour(ToggleButton::tickColourId) : Colours::white);
            for (int y : {9,14,19}) g.fillRect(9,y,16,2);
        }
    } menu;
    int ghostKind=-1, dropSlot=-1, insertion=-1, insertionY=0;
    Point<int> ghostPosition;
    struct LibraryButton : TextButton {
        Editor& owner;
        int kind, effect;
        LibraryButton(Editor& e,String name,int k,int item=-1) : TextButton(name),owner(e),kind(k),effect(item) {}
        void mouseDrag(const MouseEvent& e) override {
            TextButton::mouseDrag(e);
            if (effect>=0 && e.mouseWasDraggedSinceMouseDown())
                owner.dragEffect(effect,e.getEventRelativeTo(&owner).getPosition());
        }
        void mouseUp(const MouseEvent& e) override {
            TextButton::mouseUp(e);
            if (effect>=0 && owner.ghostKind==effect)
                owner.finishDrag(e.getEventRelativeTo(&owner).getPosition());
        }
        void paintButton(Graphics& g,bool over,bool down) override {
            bool header=kind>=0;
            buttonFace(g,getLocalBounds().toFloat(),0,over,down || (header && getToggleState()));
            g.setColour(header ? owner.mint : Colours::white);
            g.setFont(owner.uiFont(header ? 13.f : 15.f));
            smoothText(g,getButtonText(),header ? 34 : 14,0,header ? 138 : 176,getHeight(),Justification::centredLeft);
            if (!header) return;
            if (getToggleState()) g.drawLine(177,15,187,15,2);
            else g.drawArrow(Line<float>(177,15,187,15),1.5f,9,5);
            g.addTransform(AffineTransform::scale(.75f).translated(8,6));
            owner.icon(g,kind);
        }
    };
    OwnedArray<LibraryButton> choices;
    void layoutLibrary() {
        int y=0;
        bool expanded=false;
        for (auto* button:choices) {
            bool header=button->kind>=0;
            button->setVisible(header || expanded);
            if (header) expanded=button->getToggleState();
            if (!button->isVisible()) continue;
            button->setBounds(0,y,196,header ? 30 : 32);
            y+=header ? 32 : 35;
        }
        library.setSize(196,y);
    }
    static void drawClose(Graphics& g,Rectangle<float> box,bool over,Colour accent) {
        float radius=box.getHeight()*.5f;
        if (over) glow(g,box,radius,accent);
        buttonFace(g,box,radius,over,false);
        g.setColour(over ? accent : Colour(0xff66707c));
        g.drawRoundedRectangle(box,radius,1.f);
        auto cross=box.withSizeKeepingCentre(7,7);
        g.setColour(over ? accent : Colours::white);
        g.drawLine({cross.getTopLeft(),cross.getBottomRight()},1.6f);
        g.drawLine({cross.getTopRight(),cross.getBottomLeft()},1.6f);
    }
    struct CloseButton : TextButton {
        CloseButton() : TextButton("Close") {}
        void paintButton(Graphics& g,bool over,bool down) override {
            drawClose(g,getLocalBounds().toFloat().withSizeKeepingCentre(20,20),over || down,
                      findColour(ToggleButton::tickColourId));
        }
    } closePanel, closeDrawer;
    struct ForkButton : TextButton {
        ForkButton() : TextButton("Tuner") {}
        void paintButton(Graphics& g,bool over,bool down) override {
            buttonFace(g,getLocalBounds().toFloat(),6,over,down || getToggleState());
            g.setColour(getToggleState() || over ? findColour(ToggleButton::tickColourId) : Colours::white);
            Path fork;
            fork.startNewSubPath(12,6);
            fork.lineTo(12,14);
            fork.cubicTo(12,20,22,20,22,14);
            fork.lineTo(22,6);
            g.strokePath(fork,PathStrokeType(2.2f,PathStrokeType::curved,PathStrokeType::rounded));
            g.drawLine(17,18,17,24,2.2f);
            g.fillEllipse(15,22,4,4);
        }
    } tunerButton;
    struct DoublerButton : TextButton {
        DoublerButton() : TextButton("Doubler") {
            setClickingTogglesState(true);
            setTooltip("Doubler - simulate a second guitar take");
        }
        void paintButton(Graphics& g,bool over,bool down) override {
            buttonFace(g,getLocalBounds().toFloat(),6,over,down || getToggleState());
            g.setColour(getToggleState() || over ? findColour(ToggleButton::tickColourId) : Colours::white);
            g.drawEllipse(6,8,14,14,2);
            g.drawEllipse(14,8,14,14,2);
        }
    } doublerButton;
    struct TunerPopup : Component {
        Editor& owner;
        CloseButton close;
        ToggleButton mute{"Mute"};
        String note;
        double hz=0, cents=0, phase=0;
        Colour colour;
        explicit TunerPopup(Editor& e) : owner(e) {
            addAndMakeVisible(close);
            addAndMakeVisible(mute);
            close.onClick=[this]{ owner.showTuner(false); };
            mute.onClick=[this]{ owner.p.tuner.mode=mute.getToggleState() ? Tuner::muted : Tuner::monitoring; };
        }
        Rectangle<int> card() const { return getLocalBounds().withSizeKeepingCentre(504,326); }
        void resized() override {
            auto box=card();
            close.setBounds(box.getRight()-46,box.getY()+12,32,30);
            mute.setBounds(box.getX()+24,box.getBottom()-52,106,32);
        }
        void mouseDown(const MouseEvent& e) override {
            if (!card().contains(e.getPosition())) owner.showTuner(false);
        }
        void update(double frequency) {
            hz=frequency;
            if (hz>0) {
                static constexpr const char* names[]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
                double pitch=69+12*std::log2(hz/440);
                int midi=roundToInt(pitch);
                note=String(names[midi%12])+String(midi/12-1);
                cents=100*(pitch-midi);
                double error=std::abs(cents);
                colour=Colour(error<=3 ? 0xff52e99b : error<=10 ? 0xffffa338 : 0xffff575f);
                if (error>.5) phase+=jlimit(-.16,.16,cents/160);
                phase-=std::floor(phase);
            } else {
                note="--";
                cents=phase=0;
                colour=Colour(0xff71808e);
            }
            setName(hz>0 ? note+" "+String(cents,1)+" cents" : "Play a note");
            repaint();
        }
        void paint(Graphics& g) override {
            g.fillAll(Colours::black.withAlpha(.65f));
            auto box=card();
            g.setOrigin(box.getPosition());
            auto frame=box.withZeroOrigin().toFloat();
            g.setColour(Colour(0xff161a21));
            g.fillRoundedRectangle(frame,14);
            g.setColour(Colour(0xff424a55));
            g.drawRoundedRectangle(frame,14,1);
            auto label=[&](String s,float size,Colour ink,int x,int y,int w,int h,Justification align) {
                g.setColour(ink);
                g.setFont(owner.uiFont(size));
                smoothText(g,s,x,y,w,h,align);
            };
            Colour dim(0xffadb7c5);
            label("STROBE TUNER",15,dim,24,13,220,28,Justification::centredLeft);
            label(note,75,colour,24,46,456,76,Justification::centred);
            label(hz>0 ? String(hz,2)+" Hz" : "Play a note",17,dim,24,120,456,24,Justification::centred);
            g.setColour(Colour(0xff090c11));
            g.fillRoundedRectangle(24,158,456,76,7);
            {
                Graphics::ScopedSaveState save(g);
                g.reduceClipRegion(32,165,440,62);
                for (int row=0;row<3;++row) {
                    float spacing=float(22<<row);
                    g.setColour(colour.withAlpha(hz>0 ? .9f : .22f));
                    for (int i=-12;i<=12;++i)
                        g.fillRect(252.f+(i+float(phase)-.25f)*spacing,166.f+row*21,spacing*.5f,18.f);
                }
            }
            g.setColour(Colours::white);
            g.drawLine(252,152,252,239,2);
            label("FLAT",13,dim,25,237,80,24,Justification::centredLeft);
            label("SHARP",13,dim,398,237,80,24,Justification::centredRight);
            if (hz>0) label((cents>=.05 ? String("+") : String())+String(std::abs(cents)<.05 ? 0. : cents,1)+" cents",
                            18,colour,130,238,244,26,Justification::centred);
            label("A4 = 440 Hz",15,dim,310,274,170,32,Justification::centredRight);
        }
    } tunerPopup{*this};
    void showTuner(bool open) {
        if (open) {
            p.tuner.reset();
            tunerPopup.update(0);
            tunerPopup.mute.setToggleState(true,dontSendNotification);
        }
        p.tuner.mode=open ? Tuner::muted : Tuner::closed;
        tunerButton.setToggleState(open,dontSendNotification);
        tunerPopup.setVisible(open);
    }
    int slot=-1;
    bool inspecting=false;
    Viewport routing, inspector;
    TextButton load{"Load file"}, extend{"Add column"};
    Slider control, secondary, mix, space, pan, eq[10], cutoff[2];
    Label mixUnit, spaceUnit, panUnit;
    int fileTarget=-1;
    Array<File> siblings;
    struct FileList : ListBox {
        FileList() : ListBox("Audition files") { setOutlineThickness(1); }
        void paintOverChildren(Graphics& g) override {
            g.setGradientFill(ColourGradient(Colour(0xff777b84),0,0,Colour(0xff35383e),0,float(getHeight()),false));
            g.drawRect(getLocalBounds(),1);
        }
    } files;
    Label folder, details[6];
    Label cutoffNames[2];
    Label eqLabels[10];
    Label title, unit, status, secondaryUnit;
    std::unique_ptr<FileChooser> chooser;
    int index=0, drag=-1;
    #include "EqualizerPanel.h"
    Colour mint{0xff61e5bf};
    static constexpr int pitch=106, centre=124;

    Editor(Processor& proc) : p(proc) {
        theme.setDefaultSansSerifTypeface(montserrat);
        for (auto id : {int(ComboBox::backgroundColourId),int(TextButton::buttonColourId),
                        int(PopupMenu::backgroundColourId),int(Slider::textBoxBackgroundColourId)})
            theme.setColour(id,Colour(0xff20242c));
        theme.setColour(ComboBox::outlineColourId,Colour(0xff373e49));
        theme.setColour(Slider::textBoxOutlineColourId,Colours::transparentBlack);
        theme.setColour(ToggleButton::tickColourId,mint);
        setLookAndFeel(&theme);
        addAndMakeVisible(inputMode);
        addAndMakeVisible(quality);
        inputMode.addItemList({"Stereo","Mono"},1);
        quality.addItemList({"Off","2x","4x","8x"},1);
        inputMode.onChange=[this]{ p.mono=inputMode.getSelectedId()==2; };
        quality.onChange=[this]{
            p.changeQuality(quality.getSelectedId()-1);
            refresh(index);
        };
        addAndMakeVisible(routing);
        addAndMakeVisible(menu);
        menu.onClick=[this]{ openLibrary(-1); };
        addChildComponent(drawer);
        drawer.setViewedComponent(&library,false);
        auto group=[&](String name,std::initializer_list<int> kinds) {
            auto* header=choices.add(new LibraryButton(*this,name,*kinds.begin()));
            library.addAndMakeVisible(header);
            header->setClickingTogglesState(true);
            header->onClick=[this]{ layoutLibrary(); };
            for (int k:kinds) {
                auto* button=choices.add(new LibraryButton(*this,effects[k].name,-1,k));
                library.addChildComponent(button);
                button->setMouseCursor(MouseCursor::DraggingHandCursor);
                button->onClick=[this,k]{
                    if (ghostKind>=0) return;
                    int target=slot;
                    if (target<0)
                        for (int i=1;editable(i);++i)
                            if (!rows[i] && !rect(i).isEmpty()) { target=i; break; }
                    addEffect(k,target);
                };
            }
        };
        group("AMP & CAB",{Amp,Cab});
        group("DRIVE",{Screamer,Klon,TS9,SD1,OCD,Boost});
        group("DYNAMICS",{Solid,Fet});
        group("UTILITY",{Gate});
        group("EQ",{Parametric,Graphic});
        group("PITCH & MODULATION",{Pitch,Chorus,Flanger,Tremolo,Phaser});
        group("DELAY",{Slap,Digital,Tape,Ping,HallDelay,MindHallDelay});
        group("REVERB",{Plate,Room,Shimmer,Spring,Hall});
        layoutLibrary();
        addChildComponent(closeDrawer);
        closeDrawer.onClick=[this]{ dismiss(); };
        addChildComponent(equalizerPanel);
        addChildComponent(closePanel);
        closePanel.onClick=[this]{ dismiss(); };
        addAndMakeVisible(inspector);
        addAndMakeVisible(extend);
        routing.setViewedComponent(&grid,false);
        inspector.setViewedComponent(&panel,false);
        for (Component* c:std::initializer_list<Component*>{&load,&control,&secondary,&secondaryUnit,&title,&unit,&status})
            panel.addAndMakeVisible(c);
        title.setBounds(28,12,330,42);
        title.setFont(uiFont(25.f));
        status.setBounds(28,58,410,48);
        load.setBounds(14,6,96,28);
        panel.addChildComponent(modelSize);
        panel.addChildComponent(folder);
        folder.setBounds(116,6,194,28);
        folder.setColour(Label::textColourId,mint);
        folder.setFont(uiFont(14.f));
        panel.addChildComponent(files);
        files.setModel(this);
        files.setBounds(14,39,296,149);
        files.setRowHeight(22);
        files.setColour(ListBox::backgroundColourId,Colour(0xff101218));
        for (int i=0;i<6;++i) {
            panel.addChildComponent(details[i]);
            details[i].setBounds(326,39+i*19,190,19);
            details[i].setFont(uiFont(14.f));
            details[i].setColour(Label::textColourId,i==0 ? mint : Colours::lightgrey);
        }
        modelSize.setBounds(330,158,174,30);
        modelSize.onClick=[this] {
            auto old=rows[index];
            if (old->switchable) replaceCapture(old,old->path,modelSize.getToggleState());
        };
        control.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
        control.setTextBoxStyle(Slider::TextBoxBelow,false,90,24);
        for (auto* caption : {&unit,&secondaryUnit,&mixUnit})
            caption->setJustificationType(Justification::centred);
        secondaryUnit.setBounds(580,16,140,28);
        secondary.setBounds(580,44,140,142);
        secondary.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
        secondary.setTextBoxStyle(Slider::TextBoxBelow,false,90,24);
        secondary.onValueChange=[this]{ rows[index]->extra=float(secondary.getValue()); };
        panel.addChildComponent(mix);
        panel.addChildComponent(mixUnit);
        mixUnit.setText("Mix %",dontSendNotification);
        mixUnit.setBounds(720,16,140,28);
        mix.setBounds(720,44,140,142);
        mix.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
        mix.setTextBoxStyle(Slider::TextBoxBelow,false,90,24);
        mix.setRange(0,100,.01);
        mix.setDoubleClickReturnValue(true,38);
        mix.onValueChange=[this]{ rows[index]->delayMix=float(mix.getValue()); };
        panel.addChildComponent(space);
        panel.addChildComponent(spaceUnit);
        spaceUnit.setText("Space %",dontSendNotification);
        spaceUnit.setJustificationType(Justification::centred);
        spaceUnit.setBounds(860,16,140,28);
        space.setBounds(860,44,140,142);
        space.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
        space.setTextBoxStyle(Slider::TextBoxBelow,false,90,24);
        space.setRange(0,100,.1);
        space.onValueChange=[this]{ rows[index]->space=float(space.getValue()); };
        panel.addChildComponent(pan);
        panel.addChildComponent(panUnit);
        panUnit.setBounds(930,27,96,28);
        panUnit.setJustificationType(Justification::centred);
        panUnit.setText("Pan",dontSendNotification);
        pan.setBounds(930,55,96,112);
        pan.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
        pan.setTextBoxStyle(Slider::TextBoxBelow,false,90,24);
        pan.setRange(-100,100,1);
        pan.setDoubleClickReturnValue(true,0);
        pan.textFromValueFunction=[](double v) {
            return v==0 ? String("Center") : String(std::abs(int(v)))+(v<0 ? " L" : " R");
        };
        pan.valueFromTextFunction=[](const String& text) {
            auto value=text.retainCharacters("-0123456789").getDoubleValue();
            return text.containsIgnoreCase("L") ? -std::abs(value) : value;
        };
        pan.onValueChange=[this]{ rows[index]->pan=float(pan.getValue()); };
        for (int j=0;j<10;++j) {
            panel.addChildComponent(eq[j]);
            panel.addChildComponent(eqLabels[j]);
            eqLabels[j].setJustificationType(Justification::centred);
            eq[j].setTextBoxStyle(Slider::TextBoxBelow,false,62,22);
            eq[j].setColour(Slider::trackColourId,mint);
            eq[j].onValueChange=[this,j] {
                auto& b=*rows[index];
                if (b.k==Graphic || b.k==Amp || b.drive()) b.bands[j]=float(eq[j].getValue());
            };
        }
        for (int j=0;j<2;++j) {
            auto& knob=cutoff[j];
            auto& label=cutoffNames[j];
            panel.addChildComponent(knob);
            panel.addChildComponent(label);
            label.setBounds(706+j*154,27,110,28);
            label.setJustificationType(Justification::centred);
            label.setText(j ? "Low-pass" : "High-pass",dontSendNotification);
            knob.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
            knob.setBounds(706+j*154,55,110,112);
            knob.setTextBoxStyle(Slider::TextBoxBelow,false,100,24);
            knob.setRange(j ? 20 : 0,20000,1);
            knob.setSkewFactorFromMidPoint(j ? 5000 : 500);
            knob.setDoubleClickReturnValue(true,j ? 20000 : 0);
            knob.setTextValueSuffix(" Hz");
            knob.onValueChange=[this,j]{
                auto& b=*rows[index];
                (j ? b.lowPass : b.highPass)=float(cutoff[j].getValue());
            };
        }
        extend.onClick=[this] {
            if (rows.size()>=8194) return;
            auto next=rows;
            next.insert(next.end()-1,2,Node{});
            next.layout.push_back('s');
            commit(std::move(next),index==int(rows.size())-1 ? index+2 : index);
            routing.setViewPosition(grid.getWidth(),0);
        };
        control.onValueChange=[this]{
            rows[index]->value=float(control.getValue());
            if (selectedLevel) selectedLevel->setValue(control.getValue(),dontSendNotification);
        };
        load.onClick=[this]{ choose(); };
        addAndMakeVisible(tunerButton);
        addAndMakeVisible(doublerButton);
        doublerButton.onClick=[this]{
            p.doubler.enabled=doublerButton.getToggleState();
            updateInputMode();
        };
        tunerButton.onClick=[this]{ showTuner(!tunerPopup.isVisible()); };
        addChildComponent(tunerPopup);


        setSize(1100,620);
        p.addChangeListener(this);
        startTimerHz(30);
        refresh(0);
    }
    ~Editor() override {
        stopTimer();
        p.tuner.mode=Tuner::closed;
        files.setModel(nullptr);
        p.removeChangeListener(this);
        setLookAndFeel(nullptr);
    }
    void dismiss() {
        inspecting=false;
        drawer.setVisible(false);
        ghostKind=dropSlot=insertion=-1;
        slot=-1;
        resized();
        repaint();
    }
    void mouseDown(const MouseEvent& e) override {
        if (e.y>=76 && !inspector.getBounds().contains(e.getPosition())) dismiss();
    }
    void resized() override {
        int w=getWidth(), h=getHeight();
        inputMode.setBounds(148,18,86,30);
        tunerButton.setBounds(242,18,34,30);
        doublerButton.setBounds(w-309,18,34,30);
        tunerPopup.setBounds(0,66,w,h-66);
        quality.setBounds(w-184,18,66,30);
        extend.setBounds(w-108,18,98,30);
        bool open=drawer.isVisible();
        menu.setBounds(16,80,34,29);
        menu.setVisible(!open);
        closeDrawer.setVisible(open);
        drawer.setBounds(16,118,218,h-134);
        closeDrawer.setBounds(184,80,30,28);
        int left=open ? 244 : 20;
        routing.setBounds(left,76,w-left-20,inspecting ? 265 : h-96);
        grid.setSize(jmax(int(rows.size()/2+1)*pitch,routing.getWidth()),routing.getHeight()-18);
        bool showEQ=inspecting && !rows.empty() && rows[index]->equalizer!=nullptr;
        equalizerPanel.attach(showEQ ? rows[index] : Node{});
        equalizerPanel.setVisible(showEQ);
        int top=equalizerPanel.expanded ? 66 : 330;
        equalizerPanel.setBounds(0,top,w,h-top);
        inspector.setVisible(inspecting && !showEQ);
        closePanel.setVisible(inspecting);
        closePanel.setBounds(showEQ ? w-43 : w-57,showEQ ? top+2 : 355,30,28);
        inspector.setBounds(20,386,w-40,h-398);
        bool wide=!rows.empty() && (rows[index]->k==Graphic || rows[index]->k==Amp || rows[index]->k==Cab || rows[index]->hallDelay());
        panel.setSize(jmax(wide ? 1040 : 890,getWidth()-60),204);
    }
    void changeListenerCallback(ChangeBroadcaster*) override { refresh(index); }
    bool editable(int i) const { return i>0 && i<int(rows.size())-1; }
    void commit(Chain next,int target) {
        const ScopedLock lock(p.edit);
        if (rows!=p.chain) { refresh(0); return; }
        p.publish(std::move(next));
        refresh(target);
    }
    void rebuildLevels() {
        selectedLevel=nullptr;
        levelsOnGrid.clear();
        for (int i=1;i<int(rows.size())-1;++i) {
            if (!rows[i] || rows[i]->k!=Cab) continue;
            auto* knob=levelsOnGrid.add(new IRLevel);
            knob->setColour(Slider::rotarySliderFillColourId,blockColour(*rows[i]));
            grid.addAndMakeVisible(knob);
            auto box=rect(i);
            knob->setBounds(box.getCentreX()-34,box.getCentreY()-33,30,30);
            knob->setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
            knob->setTextBoxStyle(Slider::NoTextBox,false,0,0);
            knob->setName("Cabinet IR level");
            knob->setRange(effects[Cab].low,effects[Cab].high,.01);
            knob->setDoubleClickReturnValue(true,0);
            knob->setTextValueSuffix(" dB");
            knob->setPopupDisplayEnabled(true,false,this);
            knob->setValue(rows[i]->value.load(),dontSendNotification);
            if (index==i) selectedLevel=knob;
            knob->onValueChange=[this,i,knob]{
                rows[i]->value=float(knob->getValue());
                if (index==i) control.setValue(knob->getValue(),dontSendNotification);
            };
        }
    }
    void refresh(int target) {
        const ScopedLock lock(p.edit);
        rows=p.chain;
        inputMode.setSelectedId(p.mono.load() ? 2 : 1,dontSendNotification);
        doublerButton.setToggleState(p.doubler.enabled.load(),dontSendNotification);
        updateInputMode();
        quality.setSelectedId(p.stages+1,dontSendNotification);
        if (!editable(slot) || rows[slot]) slot=-1;
        index=target>=0 && target<int(rows.size()) && rows[target] ? target : 0;
        rebuildLevels();
        auto b=rows[index];
        int k=b->k;
        title.setText(effects[k].name,dontSendNotification);
        for (auto* dial : {&control,&secondary,&mix,&space,&pan,&cutoff[0],&cutoff[1]})
            dial->setColour(Slider::rotarySliderFillColourId,blockColour(*b));
        pan.setVisible(k==Amp);
        panUnit.setVisible(k==Amp);
        pan.setValue(b->pan.load(),dontSendNotification);
        unit.setText(effects[k].unit,dontSendNotification);
        load.setVisible(k==Amp || k==Cab);
        updateFiles(*b);
        mix.setVisible(b->isDelay());
        mixUnit.setVisible(b->isDelay());
        mix.setValue(b->delayMix.load(),dontSendNotification);
        space.setVisible(b->hallDelay());
        spaceUnit.setVisible(b->hallDelay());
        space.setDoubleClickReturnValue(true,k==MindHallDelay ? 70 : 50);
        space.setValue(b->space.load(),dontSendNotification);
        for (int j=0;j<2;++j) {
            cutoffNames[j].setVisible(k==Cab);
            cutoff[j].setVisible(k==Cab);
            cutoff[j].setValue(j ? b->lowPass.load() : b->highPass.load(),dontSendNotification);
        }
        modelSize.setVisible(k==Amp && b->switchable);
        modelSize.setToggleState(b->lite,dontSendNotification);
        status.setText(b->error.isNotEmpty() ? b->error+"  /  bypassed" :
            (editable(index) ? "Drop between blocks to insert or on a block to swap" : "Fixed gain stage"),dontSendNotification);
        resized();
        control.setVisible(k!=Graphic);
        bool capture=k==Amp || k==Cab;
        title.setBounds(capture ? Rectangle<int>(326,4,190,34) : Rectangle<int>(28,12,330,42));
        status.setVisible(!capture || b->error.isNotEmpty());
        status.setBounds(capture ? Rectangle<int>(326,39,190,60) : Rectangle<int>(28,58,k==Graphic ? 260 : 400,48));
        for (int i=0;i<6;++i) {
            details[i].setVisible(capture && b->error.isEmpty() && i<b->details.size());
            details[i].setText(b->details[i],dontSendNotification);
            details[i].setTooltip(b->details[i]);
        }
        int gainX=k==Amp ? 530 : 552;
        int gainWidth=k==Amp ? 96 : 110;
        unit.setBounds(capture ? Rectangle<int>(gainX,27,gainWidth,28) : Rectangle<int>(440,16,140,28));
        control.setBounds(capture ? Rectangle<int>(gainX,55,gainWidth,112) : Rectangle<int>(440,44,140,142));
        for (int j=0;j<10;++j) {
            bool graphic=k==Graphic;
            bool visible=graphic || (b->drive() && j==0) || (k==Amp && j<3);
            eq[j].setVisible(visible);
            eqLabels[j].setVisible(visible);
            if (!visible) continue;
            int x=graphic ? 308+j*72 : k==Amp ? 630+j*100 : 720;
            int width=graphic ? 72 : k==Amp ? 96 : 140;
            eq[j].setSliderStyle(graphic ? Slider::LinearVertical : Slider::RotaryHorizontalVerticalDrag);
            eq[j].setColour(Slider::rotarySliderFillColourId,blockColour(*b));
            eqLabels[j].setBounds(x,k==Amp ? 27 : 16,width,28);
            eqLabels[j].setText(graphic ? String(centres[j])+" Hz" : String(k==Amp ? (j==0 ? "Bass dB" : j==1 ? "Mid dB" : "Treble dB") : b->drive() ? "Level dB" : "Q"),dontSendNotification);
            eq[j].setBounds(x,eqLabels[j].getBottom(),width,k==Amp ? 112 : 142);
            eq[j].setRange(b->drive() ? -60 : -18,18,.1);
            eq[j].setDoubleClickReturnValue(true,0);
            eq[j].setValue(b->bands[j].load(),dontSendNotification);
        }
        control.setRange(effects[k].low,effects[k].high,k==Pitch ? 1 : .01);
        control.setValue(b->value.load(),dontSendNotification);
        secondary.setVisible(*effects[k].second!=0);
        secondaryUnit.setText(effects[k].second,dontSendNotification);
        secondary.setRange(effects[k].min2,effects[k].max2,1);
        secondary.setValue(b->extra.load(),dontSendNotification);
        inspector.setViewPosition(0,0);
        grid.repaint();
        repaint();
    }
    Rectangle<int> rect(int i) const {
        bool lower=editable(i) && i%2==0;
        if (lower && !rows.split(i)) return {};
        int y=centre+(rows.split(i) ? (lower ? 60 : -60) : 0);
        return {((i+1)/2)*pitch+15,y-37,76,74};
    }
    Rectangle<int> forkButton(int i) const {
        return {rect(i).getCentreX()-pitch/2-12,centre-12,24,24};
    }
    void toggleFork(int i) {
        auto next=rows;
        int col=i/2;
        if (!next.split(i)) next.layout[col]='f';
        else {
            // Flatten both lanes in signal order without discarding either effect.
            int end=col+1;
            while (end<int(next.layout.size()) && next.layout[end]=='c') ++end;
            std::vector<Node> occupied;
            for (int lane=0;lane<2;++lane)
                for (int c=col;c<end;++c)
                    if (next[2*c+1+lane]) occupied.push_back(next[2*c+1+lane]);
            int count=jmax(end-col,int(occupied.size()));
            if (int(next.layout.size())+count-(end-col)>4096) return;
            next.erase(next.begin()+i,next.begin()+2*end+1);
            next.insert(next.begin()+i,2*count,Node{});
            next.layout.replace(col,end-col,count,'s');
            for (int j=0;j<int(occupied.size());++j) next[i+2*j]=occupied[j];
        }
        drawer.setVisible(false);
        slot=-1;
        inspecting=false;
        commit(std::move(next),0);
    }
    int hit(Point<int> point) const {
        for (int i=0;i<int(rows.size());++i) if (rect(i).contains(point)) return i;
        return -1;
    }
    void openLibrary(int target) {
        inspecting=false;
        slot=target;
        drawer.setVisible(true);
        resized();
        if (editable(slot))
            routing.setViewPosition(jmax(0,rect(slot).getCentreX()-routing.getWidth()/2),0);
        drawer.setViewPosition(0,0);
        repaint();
    }
    // A gap points to the slot on its right. The centre of a fork is serial.
    int gapAt(Point<int> point) const {
        int boundary=roundToInt(float(point.x)/pitch);
        if (boundary<1 || boundary>int(rows.layout.size())+1 || std::abs(point.x-boundary*pitch)>15) return -1;
        int target=2*boundary-1;
        int dy=point.y-centre;
        if (rows.split(target) && std::abs(std::abs(dy)-60)<=32)
            return target+(dy>0 ? 1 : 0);
        if (std::abs(dy)>32 || (rows.split(target) && !rows.fork(target))) return -1;
        return target;
    }
    void showGap(Point<int> point) {
        insertion=gapAt(point);
        if (insertion>=0) insertionY=std::abs(point.y-centre)<=32 ? centre : rect(insertion).getCentreY();
    }
    void insertEffect(int target,Node node,int source,bool serial) {
        auto next=rows;
        const int col=(target-1)/2;
        const bool lane=next.split(target) && !serial;
        const int endCol=int(next.layout.size());
        int end=col;
        while (end<endCol && (lane ? (end==col || next.layout[end]=='c') : next.layout[end]=='s')) ++end;
        if (source>=0) {
            next[source].reset();
            // Moving forward within a run closes the vacancy behind the block.
            if (source<target && (target-source)%2==0 && next.split(source)==lane) {
                int i=source;
                while (i<target && next.split(i)==lane && (!lane || !next.fork(i+2))) i+=2;
                if (i==target && (!lane || next.layout[col]=='c')) {
                    for (int j=source;j<target-2;j+=2) next[j]=std::move(next[j+2]);
                    next[target-2]=node;
                    commit(std::move(next),target-2);
                    return;
                }
            }
        }
        int free=target;
        while ((free-1)/2<end && next[free]) free+=2;
        if ((free-1)/2==end) {
            if (endCol>=4096) return;
            next.insert(next.begin()+2*end+1,2,Node{});
            next.layout.insert(size_t(end),1,lane ? 'c' : 's');
        }
        for (int j=free;j>target;j-=2) next[j]=std::move(next[j-2]);
        next[target]=node;
        drawer.setVisible(false);
        slot=-1;
        inspecting=true;
        commit(std::move(next),target);
    }
    void addEffect(int kind,int target) {
        const ScopedLock lock(p.edit);
        if (!editable(target) || rows[target] || rect(target).isEmpty() || rows!=p.chain) return;
        auto next=rows;
        next[target]=std::make_shared<Block>(kind);
        next[target]->prepare(p.rate);
        drawer.setVisible(false);
        slot=-1;
        inspecting=true;
        commit(std::move(next),target);
    }
    int emptySlotAt(Point<int> point) const {
        if (!routing.getBounds().contains(point)) return -1;
        auto local=grid.getLocalPoint(this,point);
        int i=hit(local);
        return editable(i) && !rows[i] ? i : -1;
    }
    void dragEffect(int kind,Point<int> point) {
        ghostKind=kind;
        ghostPosition=point;
        if (routing.getBounds().contains(point)) {
            auto local=routing.getLocalPoint(this,point);
            routing.autoScroll(local.x,local.y,24,16);
        }
        dropSlot=emptySlotAt(point);
        if (routing.getBounds().contains(point)) showGap(grid.getLocalPoint(this,point));
        else insertion=-1;
        repaint();
    }
    void finishDrag(Point<int> point) {
        int kind=ghostKind;
        ghostKind=dropSlot=insertion=-1;
        repaint();
        auto local=grid.getLocalPoint(this,point);
        int gap=gapAt(local);
        if (gap>=0 && routing.getBounds().contains(point)) {
            const ScopedLock lock(p.edit);
            auto node=std::make_shared<Block>(kind);
            node->prepare(p.rate);
            insertEffect(gap,node,-1,std::abs(local.y-centre)<=32);
            return;
        }
        addEffect(kind,emptySlotAt(point));
    }
    void paintOverChildren(Graphics& g) override {
        if (ghostKind<0) return;
        g.setOrigin(ghostPosition.x-12,ghostPosition.y-12);
        g.setColour(mint);
        icon(g,ghostKind);
    }
    void drop(Point<int> point) {
        insertion=-1;
        grid.repaint();
        int gap=gapAt(point);
        if (editable(drag) && gap>=0) {
            insertEffect(gap,rows[drag],drag,std::abs(point.y-centre)<=32);
            drag=-1;
            return;
        }
        int dst=hit(point);
        if (!editable(drag) || !editable(dst) || drag==dst) return;
        auto next=rows;
        std::swap(next[drag],next[dst]);
        commit(std::move(next),dst);
        drag=-1;
    }
    Rectangle<int> removeBounds(int i) const {
        auto box=rect(i);
        return {box.getRight()-23,box.getY()+2,21,21};
    }
    void removeBlock(int i) {
        if (!editable(i) || !rows[i]) return;
        auto next=rows;
        next[i].reset();
        if (index==i) inspecting=false;
        commit(std::move(next),index==i ? 0 : index);
    }
    void pick(Point<int> point) {
        int i=hit(point);
        drag=-1;
        if (i<0) {
            for (int j=1;editable(j);j+=2)
                if ((!rows.split(j) || rows.fork(j)) && forkButton(j).contains(point)) {
                    toggleFork(j);
                    return;
                }
            dismiss();
            return;
        }
        if (rows[i]) {
            if (editable(i) && removeBounds(i).contains(point)) {
                removeBlock(i);
                return;
            }
            drawer.setVisible(false);
            slot=-1;
            inspecting=true;
            refresh(i);
            drag=i;
        } else {
            openLibrary(i);
        }
    }
    static String filePattern(int kind) {
        return kind==Amp ? "*.nam" : "*.wav;*.aif;*.aiff;*.flac";
    }
    static int captureType(const StringArray& paths) {
        if (paths.size()!=1 || !File::isAbsolutePath(paths[0])) return -1;
        File file(paths[0]);
        for (int kind : {Amp,Cab})
            if (WildcardFileFilter(filePattern(kind),{},{}).isFileSuitable(file)) return kind;
        return -1;
    }
    bool isInterestedInFileDrag(const StringArray& paths) override {
        int kind=captureType(paths);
        return kind>=0 && std::any_of(rows.begin(),rows.end(),[kind](const Node& b){ return b && b->k==kind; });
    }
    int captureAt(const StringArray& paths,Point<int> point) const {
        int i=-1;
        if (routing.getBounds().contains(point)) i=hit(grid.getLocalPoint(this,point));
        else if (inspecting && inspector.getBounds().contains(point)) i=index;
        return editable(i) && rows[i] && rows[i]->k==captureType(paths) ? i : -1;
    }
    void fileDragMove(const StringArray& paths,int x,int y) override {
        int target=captureAt(paths,{x,y});
        if (target==fileTarget) return;
        fileTarget=target;
        grid.repaint();
    }
    void fileDragEnter(const StringArray& paths,int x,int y) override { fileDragMove(paths,x,y); }
    void fileDragExit(const StringArray&) override { fileTarget=-1; grid.repaint(); }
    void filesDropped(const StringArray& paths,int x,int y) override {
        fileDragExit(paths);
        int target=captureAt(paths,{x,y});
        if (target<0 || !File(paths[0]).existsAsFile()) return;
        replaceCapture(rows[target],paths[0],false,true);
    }
    int getNumRows() override { return siblings.size(); }
    void paintListBoxItem(int row,Graphics& g,int width,int height,bool selected) override {
        if (!isPositiveAndBelow(row,siblings.size())) return;
        if (selected) g.fillAll(Colour(0xff25343b));
        g.setColour(siblings[row]==File(rows[index]->path) ? mint : Colours::white);
        g.setFont(uiFont(14.f));
        g.drawText(siblings[row].getFileName(),6,0,width-12,height,Justification::centredLeft);
    }
    void listBoxItemDoubleClicked(int row,const MouseEvent&) override {
        if (!isPositiveAndBelow(row,siblings.size())) return;
        auto path=siblings[row].getFullPathName();
        auto old=rows[index];
        if (siblings[row]!=File(old->path) || old->error.isNotEmpty()) replaceCapture(old,path,false);
    }
    static File folderSetting(int kind) {
        auto base=SystemStats::getEnvironmentVariable("RIFFBOX_SETTINGS_DIR",{});
        auto dir=File::isAbsolutePath(base) ? File(base)
            : File::getSpecialLocation(File::userApplicationDataDirectory).getChildFile("Riffbox");
        return dir.getChildFile(kind==Amp ? "nam-folder.txt" : "ir-folder.txt");
    }
    static File lastFolder(int kind) {
        auto path=folderSetting(kind).loadFileAsString();
        return File::isAbsolutePath(path) && File(path).isDirectory() ? File(path) : File{};
    }
    void updateFiles(const Block& block) {
        bool capture=inspecting && (block.k==Amp || block.k==Cab);
        File current=File::isAbsolutePath(block.path) ? File(block.path) : File{};
        File directory=current.getParentDirectory();
        if (capture && !directory.isDirectory()) directory=lastFolder(block.k);
        bool show=capture && directory.isDirectory();
        files.setVisible(show);
        folder.setVisible(show);
        if (!show) return;
        folder.setText(String(block.k==Amp ? "NAM" : "IR")+"  /  "+directory.getFileName(),dontSendNotification);
        siblings=directory.findChildFiles(File::findFiles,false,filePattern(block.k));
        siblings.sort();
        files.updateContent();
        int row=siblings.indexOf(current);
        if (row<0) files.deselectAllRows();
        else files.selectRow(row);
        if (row>=0) files.scrollToEnsureRowIsOnscreen(row);
        files.repaint();
    }
    void choose() {
        auto old=rows[index];
        auto start=lastFolder(old->k);
        if (start==File{} && File::isAbsolutePath(old->path)) start=File(old->path).getParentDirectory();
        chooser=std::make_unique<FileChooser>("Load capture or impulse",start,filePattern(old->k));
        chooser->launchAsync(FileBrowserComponent::openMode|FileBrowserComponent::canSelectFiles,
            [safe=Component::SafePointer<Editor>(this),old](const FileChooser& fc) {
                auto file=fc.getResult();
                if (!safe || !file.existsAsFile()) return;
                safe->replaceCapture(old,file.getFullPathName(),false);
            });
    }
    void replaceCapture(Node old,const String& path,bool lite,bool select=false) {
                auto& proc=p;
                const ScopedLock lock(proc.edit);
                Chain next=proc.chain;
                auto it=std::find(next.begin(),next.end(),old);
                if (it==next.end()) return;
                auto b=std::make_shared<Block>(old->k);
                b->value=old->value.load();
                b->pan=old->pan.load();
                for (int j=0;j<3;++j) b->bands[j]=old->bands[j].load();
                b->bypass=old->bypass.load();
                b->path=path;
                b->lite=lite;
                b->copyCutoffs(*old);
                b->prepare(proc.rate);
                if (b->error.isEmpty() && (old->path!=path || old->lite==lite)) {
                    auto setting=folderSetting(b->k);
                    setting.getParentDirectory().createDirectory();
                    setting.replaceWithText(File(path).getParentDirectory().getFullPathName());
                }
                if (select) {
                    index=int(it-next.begin());
                    slot=-1;
                    drawer.setVisible(false);
                    inspecting=true;
                }
                *it=b;
                proc.publish(std::move(next));
                refresh(index);
    }
    void paint(Graphics& g) override {
        g.fillAll(Colour(0xff090b0f));
        g.setColour(Colour(0xff14171d));
        g.fillRect(0,0,getWidth(),66);
        if (inspecting) {
            g.fillRect(0,348,getWidth(),getHeight()-348);
            g.setColour(Colour(0xff39434e));
            g.fillRect(0,348,getWidth(),1);
        }
        if (drawer.isVisible()) g.fillRoundedRectangle(8,76,226,float(getHeight()-84),10);
        g.setColour(Colours::lightgrey);
        g.setFont(uiFont(12.f));
        int w=getWidth();
        smoothText(g,"Oversampling",w-267,18,80,30,Justification::centredRight);
        if (drawer.isVisible()) smoothText(g,"ADD EFFECT",25,80,140,28,Justification::centredLeft);
        g.setColour(mint);
        g.setFont(uiFont(24.f));
        smoothText(g,"RIFFBOX",13,18,98,30,Justification::centredLeft);
        g.setFont(uiFont(14.f));
        g.setColour(Colour(0xffadb7c5));
        g.setFont(uiFont(13.f));
        smoothText(g,JucePlugin_VersionString,109,20,37,30,Justification::centredLeft);
        int span=(w-596)/2;
        int step=jlimit(7,13,(span-35)/10);
        bool showDb=span>=232;
        constexpr float thresholds[]={-60,-48,-36,-24,-18,-12,-9,-6,-3,0};
        for (int i=0;i<2;++i) {
            int x=284+i*span+(span-32-step*10-(showDb ? 70 : 0))/2;
            g.setColour(Colours::lightgrey);
            smoothText(g,i ? "OUT" : "IN",x,18,28,30,Justification::centredLeft);
            if (showDb)
                smoothText(g,levels[i]<-60 ? "-inf dBFS" : String(levels[i],1)+" dBFS",
                           x+32+10*step,18,70,30,Justification::centredLeft);
            for (int j=0;j<10;++j) {
                Colour led(j<5 ? 0xff45e588 : j<8 ? 0xffffd747 : 0xffff535b);
                g.setColour(levels[i]>=thresholds[j] ? led : led.withAlpha(.18f));
                g.fillRect(x+29+j*step,25,step-2,16);
            }
        }
    }
    static void glow(Graphics& g,Rectangle<float> box,float radius,Colour colour) {
        for (int i=8;i>0;--i) {
            float t=1.f-i/9.f;
            g.setColour(colour.withAlpha(.095f*t*t));
            g.drawRoundedRectangle(box,radius,2.f*i);
        }
    }
    void drawGrid(Graphics& g) {
        if (rows.empty()) return;
        for (int i=1;editable(i);i+=2) {
            float x=float(rect(i).getCentreX()), a=x-pitch/2, z=x+pitch/2;
            g.setColour(Colours::lightgrey);
            if (i==1) g.drawLine(a-pitch/2,centre,a,centre,2);
            if (!editable(i+2)) g.drawLine(z,centre,z+pitch/2,centre,2);
            if (!rows.split(i)) g.drawLine(a,centre,z,centre,2);
            else {
                g.setColour(Colours::lightgrey);
                for (float dy : {-60.f,60.f}) {
                    Path line;
                    if (rows.fork(i)) {
                        line.startNewSubPath(a,centre);
                        line.cubicTo(a+12,centre,a-4,centre+dy,a+14,centre+dy);
                    } else line.startNewSubPath(a,centre+dy);
                    if (!rows.split(i+2) || rows.fork(i+2)) {
                        line.lineTo(z-14,centre+dy);
                        line.cubicTo(z+4,centre+dy,z-12,centre,z,centre);
                    } else line.lineTo(z,centre+dy);
                    g.strokePath(line,PathStrokeType(2));
                }
                if (!rows.split(i+2) || rows.fork(i+2)) g.fillEllipse(z-3,centre-3.f,6.f,6.f);
            }
        }
        for (int i=1;editable(i);i+=2) {
            if (rows.split(i) && !rows.fork(i)) continue;
            auto button=forkButton(i).toFloat();
            buttonFace(g,button,button.getHeight()*.5f,false,rows.fork(i));
            g.setColour(rows.fork(i) ? mint : Colour(0xffa4b9c9));
            g.drawEllipse(button,1);
            float x=button.getCentreX(), d=rows.fork(i) ? -1.f : 1.f;
            g.drawLine(x-6*d,centre,x-2*d,centre,1.6f);
            for (float y : {-5.f,5.f}) {
                g.drawLine(x-2*d,centre,x+3*d,centre+y,1.6f);
                g.drawLine(x+3*d,centre+y,x+7*d,centre+y,1.6f);
            }
        }
        if (insertion>=0) {
            int x=((insertion+1)/2)*pitch;
            g.setColour(mint);
            g.fillRoundedRectangle(float(x-2),float(insertionY-32),4,64,2);
        }
        for (int i=0;i<int(rows.size());++i) {
            auto box=rect(i);
            if (box.isEmpty() || !g.clipRegionIntersects(box.expanded(10))) continue;
            auto b=rows[i];
            if (!b) {
                auto outline=box.toFloat().reduced(14);
                bool target=dropSlot==i;
                g.setColour(Colour(target ? 0xff193b36 : 0xff14171d));
                g.fillRoundedRectangle(outline,10);
                if (target) glow(g,outline,10,mint);
                else if (grid.hovered==i && ghostKind<0) glow(g,outline,10,Colours::white);
                g.setColour(target ? mint : Colours::white);
                g.drawRoundedRectangle(outline,10,target ? 2.5f : 1.25f);
                if (target) continue;
                g.setColour(i==slot || grid.hovered==i ? mint : Colour(0xff90a2b1));
                g.setFont(uiFont(26.f));
                smoothText(g,"+",box,Justification::centred);
                continue;
            }
            int k=b->k;
            auto colour=blockColour(*b);
            bool enabled=!b->bypass.load() && b->error.isEmpty();
            auto outline=box.toFloat().reduced(14);
            outline=outline.withSizeKeepingCentre(outline.getWidth()*1.05f,outline.getHeight()*1.05f);
            g.setColour(Colour(0xff14171d));
            g.fillRoundedRectangle(outline,11);
            if (enabled && g.clipRegionIntersects(box.expanded(9))) glow(g,outline,11,colour);
            g.setColour(colour.withAlpha(enabled ? 1.f : .53f));
            g.drawRoundedRectangle(outline,11,inspecting && i==index ? 3.f : 1.5f);
            if (fileTarget==i) {
                glow(g,outline,11,mint);
                g.setColour(mint);
                g.drawRoundedRectangle(outline,11,3.f);
            }
            if (editable(i)) {
                drawClose(g,removeBounds(i).toFloat().reduced(1),grid.hovered==i && grid.overClose,colour);
                g.setColour(colour.withAlpha(enabled ? 1.f : .53f));
            }
            Graphics::ScopedSaveState saved(g);
            g.setOrigin(box.getCentreX()-12,box.getCentreY()-12);
            icon(g,k);
        }
    }
    void icon(Graphics& g,int k) {
        switch (k) {
            case Output: {
                Path speaker;
                speaker.startNewSubPath(1,8);
                speaker.lineTo(6,8); speaker.lineTo(12,3);
                speaker.lineTo(12,21); speaker.lineTo(6,16);
                speaker.lineTo(1,16); speaker.closeSubPath();
                g.fillPath(speaker);
                Path waves;
                waves.startNewSubPath(15,8); waves.quadraticTo(19,12,15,16);
                waves.startNewSubPath(18,4); waves.quadraticTo(26,12,18,20);
                g.strokePath(waves,PathStrokeType(2,PathStrokeType::curved,PathStrokeType::rounded));
                break;
            }
            case Input: g.drawArrow(Line<float>(1,12,23,12),2,12,7); break;
            case Amp:
                g.drawRoundedRectangle(1,2,23,20,3,2);
                for (int x=5;x<=19;x+=7) g.fillEllipse(float(x),6,3,3);
                g.drawLine(5,15,20,15,3); break;
            case Cab:
                g.drawRect(2,0,21,24,2);
                g.drawEllipse(6,6,13,13,2); g.fillEllipse(10,10,5,5); break;
            case Gate:
                g.drawLine(1,20,8,20,2); g.drawLine(8,20,15,4,2); g.drawLine(15,4,24,4,2); break;
            case Solid: case Fet:
                g.drawRoundedRectangle(1,3,22,17,3,2);
                if (k==Solid) {
                    g.drawLine(5,16,12,9,2); g.drawLine(12,9,20,9,2);
                } else {
                    g.drawLine(12,17,18,7,2); g.fillEllipse(9,14,6,5);
                    for (int x=5;x<19;x+=4) g.fillRect(x,6,1,3);
                }
                break;
            case Parametric: {
                Path curve;
                curve.startNewSubPath(0,19);
                curve.cubicTo(9,19,7,4,12,4);
                curve.cubicTo(17,4,15,19,24,19);
                g.strokePath(curve,PathStrokeType(2));
                g.fillEllipse(9,1,6,6);
                break;
            }
            case Graphic:
                for (int j=0;j<4;++j) {
                    g.fillRect(3+6*j,2,1,21);
                    g.fillRect(1+6*j,4+(j*7)%13,5,4);
                }
                break;
            case Screamer: case Klon: case TS9: case SD1: case OCD: case Boost:
                g.drawRoundedRectangle(3,1,18,22,3,2);
                for (int x=6;x<=16;x+=5) g.fillEllipse(float(x),4,3,3);
                g.setFont(uiFont(11.f));
                smoothText(g,k==Klon ? "K" : k==TS9 ? "9" : k==SD1 ? "SD" : k==OCD ? "O" : k==Boost ? "+" : "S",4,8,16,14,Justification::centred);
                break;
            case Flanger:
                for (int y=3;y<19;y+=6) g.drawLine(1,float(y),23,float(24-y),2);
                break;
            case Tremolo:
                for (int j=0;j<6;++j) {
                    int h=2+(j%3)*4;
                    g.fillRect(4*j,12-h,2,2*h);
                }
                break;
            case HallDelay: case MindHallDelay:
                for (int j=0;j<3;++j) {
                    float x=2.f+j*5;
                    g.drawLine(x,21,x,11,2);
                    g.drawLine(x+9,21,x+9,11,2);
                    g.drawEllipse(x,6,9,10,1.5f);
                }
                if (k==MindHallDelay) g.fillEllipse(10,1,4,4);
                break;
            case Slap:
                g.fillRect(3,2,4,20); g.fillRect(16,7,4,10);
                g.drawArrow(Line<float>(8,12,15,12),1,6,4);
                break;
            case Tape:
                for (int x:{1,13}) {
                    g.drawEllipse(float(x),4,10,10,2);
                    g.fillEllipse(float(x+4),8,2,2);
                }
                g.drawLine(5,18,19,18,2);
                break;
            case Plate:
                for (int y=3;y<=17;y+=7) g.drawLine(1,float(y+4),23,float(y),2);
                break;
            case Room:
                g.drawRect(2,2,20,20,2); g.drawRect(7,7,10,10,1);
                g.drawLine(2,2,7,7); g.drawLine(17,17,22,22);
                break;
            case Digital: case Ping:
                for (int j=0;j<4;++j) g.fillRect(j*6,k==Ping ? (j%2)*10 : j*3,3,14-j*2);
                break;
            case Spring: case Shimmer: case Hall:
                for (int j=0;j<3;++j) g.drawEllipse(float(j*5),float(2+j*2),14,float(20-4*j),1.5f);
                if (k==Shimmer) g.drawLine(20,0,20,7,2);
                if (k==Spring) g.drawLine(0,12,24,12,2);
                break;
            default:
                for (int x=0;x<24;++x) {
                    auto wave=[k](int t){ return 12.f+8.f*std::sin(float(t)*(.24f+.1f*(k-Phaser))); };
                    g.drawLine(float(x),wave(x),float(x+1),wave(x+1),2);
                }
        }
    }
};
struct ScaledEditor : AudioProcessorEditor {
    Editor content;
    void visibilityChanged() override {
        AudioProcessorEditor::visibilityChanged();
        if (!isVisible() && content.tunerPopup.isVisible()) content.showTuner(false);
    }
    explicit ScaledEditor(Processor& proc) : AudioProcessorEditor(proc),content(proc) {
        addAndMakeVisible(content);
        setResizable(true,true);
        setResizeLimits(740,480,2200,1240);
        setSize(1100,620);
    }
    void resized() override {
        float zoom=jlimit(.75f,2.f,jmin(getWidth()/1100.f,getHeight()/620.f));
        content.setSize(int(std::ceil(getWidth()/zoom)),int(std::ceil(getHeight()/zoom)));
        content.setTransform(AffineTransform::scale(zoom));
    }
};
AudioProcessorEditor* Processor::createEditor() { return new ScaledEditor(*this); }

