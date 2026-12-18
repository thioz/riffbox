struct Editor : Component, ChangeListener, private Timer, private ListBoxModel {
    Typeface::Ptr montserrat=Typeface::createSystemTypefaceFor(
        RiffboxFonts::MontserratRegular_ttf,RiffboxFonts::MontserratRegular_ttfSize);
    Font uiFont(float height) const { return Font(FontOptions(montserrat).withHeight(height)); }
    struct IRLevel : Slider {
        void paint(Graphics& g) override {
            auto dial=getLocalBounds().toFloat().reduced(3);
            g.setColour(Colour(0xff0d1016));
            g.fillEllipse(dial);
            auto centre=dial.getCentre();
            float start=-2.4f, angle=start+4.8f*float(valueToProportionOfLength(getValue()));
            auto arc=[&](float end,Colour colour) {
                Path line;
                line.addCentredArc(centre.x,centre.y,11,11,0,start,end,true);
                g.setColour(colour);
                g.strokePath(line,PathStrokeType(2.5f,PathStrokeType::curved,PathStrokeType::rounded));
            };
            arc(2.4f,Colour(0xff48515b));
            arc(angle,Colour(0xffff525b));
            g.setColour(Colours::white);
            g.drawLine(Line<float>(centre.getPointOnCircumference(2.f,angle),
                                    centre.getPointOnCircumference(8.f,angle)),2);
        }
    };
    OwnedArray<Slider> levelsOnGrid;
    Slider* selectedLevel=nullptr;
    float levels[2]{-90,-90};
    void timerCallback() override {
        for (int i=0;i<2;++i)
            levels[i]=jmax(levels[i]-1.2f,Decibels::gainToDecibels(p.peaks[i].exchange(0),-90.f));
        repaint(145,0,getWidth()-310,65);
    }
    Processor& p;
    Chain rows;
    struct Grid : Component {
        Editor& owner;
        explicit Grid(Editor& e) : owner(e) {}
        int hovered=-1;
        void hover(int next) {
            if (next==hovered) return;
            if (hovered>=0) repaint(owner.rect(hovered).expanded(9));
            hovered=next;
            if (hovered>=0) repaint(owner.rect(hovered).expanded(9));
        }
        void mouseMove(const MouseEvent& e) override { hover(owner.hit(e.getPosition())); }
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
    struct Theme : LookAndFeel_V4 {
        void drawLabel(Graphics& g,Label& label) override {
            smooth(g,label.getLocalBounds(),[&](Graphics& hi){ LookAndFeel_V4::drawLabel(hi,label); });
        }
        void drawButtonText(Graphics& g,TextButton& b,bool over,bool down) override {
            smooth(g,b.getLocalBounds(),[&](Graphics& hi){ LookAndFeel_V4::drawButtonText(hi,b,over,down); });
        }
        void drawToggleButton(Graphics& g,ToggleButton& b,bool over,bool down) override {
            smooth(g,b.getLocalBounds(),[&](Graphics& hi){ LookAndFeel_V4::drawToggleButton(hi,b,over,down); });
        }
    } theme;
    ComboBox inputMode, quality;
    struct ModelToggle : ToggleButton {
        ModelToggle() : ToggleButton("Lite mode") {}
        void paintButton(Graphics& g,bool over,bool down) override {
            auto track=getLocalBounds().toFloat();
            g.setColour(Colour(over || down ? 0xff39434c : 0xff242b33));
            g.fillRoundedRectangle(track,6);
            auto full=track.removeFromLeft(track.getWidth()/2);
            g.setColour(findColour(ToggleButton::tickColourId));
            g.fillRoundedRectangle((getToggleState() ? track : full).reduced(2),5);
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
    struct LibraryButton : TextButton {
        Editor& owner;
        int kind;
        LibraryButton(Editor& e,String name,int k=-1) : TextButton(name),owner(e),kind(k) {}
        void paintButton(Graphics& g,bool over,bool down) override {
            bool header=kind>=0;
            g.fillAll(Colour(down ? 0xff384950 : over ? 0xff29343c : header ? 0xff101218 : 0xff20242c));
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
    TextButton closePanel{String::charToString(0xd7)}, closeDrawer{String::charToString(0xd7)};
    int slot=-1;
    bool inspecting=false;
    Viewport routing, inspector;
    TextButton load{"Load file"}, extend{"Add column"};
    ToggleButton off{"Bypass"};
    Slider control, secondary, mix, eq[10], cutoff[2];
    Label mixUnit;
    Array<File> siblings;
    ListBox files{"Audition files"};
    Label folder;
    Label cutoffNames[2];
    Label eqLabels[10];
    Label title, unit, status, secondaryUnit;
    std::unique_ptr<FileChooser> chooser;
    int index=0, drag=-1;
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
        addChildComponent(drawer);
        drawer.setViewedComponent(&library,false);
        auto group=[&](String name,std::initializer_list<int> kinds) {
            auto* header=choices.add(new LibraryButton(*this,name,*kinds.begin()));
            library.addAndMakeVisible(header);
            header->setClickingTogglesState(true);
            header->onClick=[this]{ layoutLibrary(); };
            for (int k:kinds) {
                auto* button=choices.add(new LibraryButton(*this,effects[k].name));
                library.addChildComponent(button);
                button->onClick=[this,k]{
                    const ScopedLock lock(p.edit);
                    if (!editable(slot) || rows[slot] || rows!=p.chain) return;
                    auto next=rows;
                    next[slot]=std::make_shared<Block>(k);
                    next[slot]->prepare(p.rate);
                    int target=slot;
                    slot=-1;
                    inspecting=true;
                    commit(std::move(next),target);
                };
            }
        };
        group("AMP & CAB",{Amp,Cab});
        group("DRIVE",{Screamer,Klon,TS9});
        group("DYNAMICS",{Solid,Fet});
        group("UTILITY",{Gate});
        group("EQ",{Parametric,Graphic});
        group("PITCH & MODULATION",{Pitch,Chorus,Flanger,Tremolo,Phaser});
        group("DELAY",{Slap,Digital,Tape,Ping});
        group("REVERB",{Plate,Room,Shimmer,Spring,Hall});
        layoutLibrary();
        addChildComponent(closeDrawer);
        closeDrawer.onClick=[this]{ dismiss(); };
        addChildComponent(closePanel);
        closePanel.onClick=[this]{ dismiss(); };
        addAndMakeVisible(inspector);
        addAndMakeVisible(extend);
        routing.setViewedComponent(&grid,false);
        inspector.setViewedComponent(&panel,false);
        for (Component* c:std::initializer_list<Component*>{&load,&off,&control,&secondary,&secondaryUnit,&title,&unit,&status})
            panel.addAndMakeVisible(c);
        title.setBounds(28,12,330,42);
        title.setFont(uiFont(25.f));
        status.setBounds(28,58,410,48);
        load.setBounds(18,83,142,32);
        panel.addChildComponent(modelSize);
        panel.addChildComponent(folder);
        folder.setBounds(174,6,260,28);
        folder.setColour(Label::textColourId,mint);
        folder.setFont(uiFont(14.f));
        panel.addChildComponent(files);
        files.setModel(this);
        files.setBounds(176,34,258,154);
        files.setRowHeight(22);
        files.setColour(ListBox::backgroundColourId,Colour(0xff101218));
        modelSize.setBounds(18,121,142,32);
        modelSize.onClick=[this] {
            auto old=rows[index];
            if (old->switchable) replaceCapture(old,old->path,modelSize.getToggleState());
        };
        unit.setBounds(460,16,200,28);
        control.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
        control.setTextBoxStyle(Slider::TextBoxBelow,false,90,24);
        control.setBounds(440,44,140,142);
        control.setColour(Slider::rotarySliderFillColourId,mint);
        secondaryUnit.setBounds(600,16,145,28);
        secondary.setBounds(580,44,140,142);
        secondary.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
        secondary.setTextBoxStyle(Slider::TextBoxBelow,false,90,24);
        secondary.setColour(Slider::rotarySliderFillColourId,mint);
        secondary.onValueChange=[this]{ rows[index]->extra=float(secondary.getValue()); };
        panel.addChildComponent(mix);
        panel.addChildComponent(mixUnit);
        mixUnit.setText("Mix %",dontSendNotification);
        mixUnit.setBounds(740,16,140,28);
        mix.setBounds(720,44,140,142);
        mix.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
        mix.setTextBoxStyle(Slider::TextBoxBelow,false,90,24);
        mix.setColour(Slider::rotarySliderFillColourId,mint);
        mix.setRange(0,100,.01);
        mix.setDoubleClickReturnValue(true,38);
        mix.onValueChange=[this]{ rows[index]->delayMix=float(mix.getValue()); };
        for (int j=0;j<10;++j) {
            panel.addChildComponent(eq[j]);
            panel.addChildComponent(eqLabels[j]);
            eqLabels[j].setJustificationType(Justification::centred);
            eq[j].setSliderStyle(Slider::LinearVertical);
            eq[j].setTextBoxStyle(Slider::TextBoxBelow,false,62,22);
            eq[j].setColour(Slider::trackColourId,mint);
            eq[j].onValueChange=[this,j] {
                auto& b=*rows[index];
                if (b.k==Parametric) b.q=float(eq[j].getValue());
                if (b.k==Graphic || b.k==Amp || b.drive()) b.bands[j]=float(eq[j].getValue());
            };
        }
        for (int j=0;j<2;++j) {
            auto& knob=cutoff[j];
            auto& label=cutoffNames[j];
            panel.addChildComponent(knob);
            panel.addChildComponent(label);
            label.setBounds(580+j*140,16,140,28);
            label.setJustificationType(Justification::centred);
            label.setText(j ? "Low-pass" : "High-pass",dontSendNotification);
            knob.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
            knob.setBounds(580+j*140,44,140,142);
            knob.setTextBoxStyle(Slider::TextBoxBelow,false,100,24);
            knob.setColour(Slider::rotarySliderFillColourId,mint);
            knob.setRange(j ? 20 : 0,20000,1);
            knob.setSkewFactorFromMidPoint(j ? 5000 : 500);
            knob.setDoubleClickReturnValue(true,j ? 20000 : 0);
            knob.setTextValueSuffix(" Hz");
            knob.onValueChange=[this,j]{
                auto& b=*rows[index];
                (j ? b.lowPass : b.highPass)=float(cutoff[j].getValue());
            };
        }
        off.setBounds(32,156,130,32);
        extend.onClick=[this] {
            if (rows.size()>=8194) return;
            auto next=rows;
            next.insert(next.end()-1,2,Node{});
            next.layout.push_back('s');
            commit(std::move(next),index==int(rows.size())-1 ? index+2 : index);
            routing.setViewPosition(grid.getWidth(),0);
        };
        off.onClick=[this]{ rows[index]->bypass=off.getToggleState(); grid.repaint(); };
        control.onValueChange=[this]{
            rows[index]->value=float(control.getValue());
            if (selectedLevel) selectedLevel->setValue(control.getValue(),dontSendNotification);
        };
        load.onClick=[this]{ choose(); };


        setSize(1100,620);
        p.addChangeListener(this);
        startTimerHz(30);
        refresh(0);
    }
    ~Editor() override { stopTimer(); files.setModel(nullptr); p.removeChangeListener(this); setLookAndFeel(nullptr); }
    void dismiss() {
        inspecting=false;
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
        quality.setBounds(w-184,18,66,30);
        extend.setBounds(w-108,18,98,30);
        bool open=slot>=0;
        drawer.setVisible(open);
        closeDrawer.setVisible(open);
        drawer.setBounds(16,118,218,h-134);
        closeDrawer.setBounds(184,80,30,28);
        int left=open ? 244 : 20;
        routing.setBounds(left,76,w-left-20,inspecting ? 265 : h-96);
        grid.setSize(jmax(int(rows.size()/2+1)*pitch,routing.getWidth()),routing.getHeight()-18);
        inspector.setVisible(inspecting);
        closePanel.setVisible(inspecting);
        closePanel.setBounds(w-57,355,30,28);
        inspector.setBounds(20,386,w-40,h-398);
        panel.setSize(jmax(!rows.empty() && rows[index]->k==Graphic ? 1040 : 890,getWidth()-60),204);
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
        quality.setSelectedId(p.stages+1,dontSendNotification);
        if (!editable(slot) || rows[slot]) slot=-1;
        index=target>=0 && target<int(rows.size()) && rows[target] ? target : 0;
        rebuildLevels();
        auto b=rows[index];
        int k=b->k;
        title.setText(effects[k].name,dontSendNotification);
        unit.setText(effects[k].unit,dontSendNotification);
        load.setVisible(k==Amp || k==Cab);
        updateFiles(*b);
        mix.setVisible(b->isDelay());
        mixUnit.setVisible(b->isDelay());
        mix.setValue(b->delayMix.load(),dontSendNotification);
        for (int j=0;j<2;++j) {
            cutoffNames[j].setVisible(k==Cab);
            cutoff[j].setVisible(k==Cab);
            cutoff[j].setValue(j ? b->lowPass.load() : b->highPass.load(),dontSendNotification);
        }
        modelSize.setVisible(k==Amp && b->switchable);
        modelSize.setToggleState(b->lite,dontSendNotification);
        status.setText(b->error.isNotEmpty() ? b->error+"  /  bypassed" :
            (b->path.isEmpty() ? (editable(index) ? "Drag to another slot to move or swap" : "Fixed gain stage")
                               : File(b->path).getFileName()),dontSendNotification);
        resized();
        control.setVisible(k!=Graphic);
        bool capture=k==Amp || k==Cab;
        title.setBounds(capture ? Rectangle<int>(14,4,150,34) : Rectangle<int>(28,12,330,42));
        status.setBounds(capture ? Rectangle<int>(14,37,150,44) : Rectangle<int>(28,58,k==Graphic ? 260 : 400,48));
        off.setTopLeftPosition(capture ? 18 : 32,156);
        for (int j=0;j<10;++j) {
            bool graphic=k==Graphic;
            bool visible=graphic || ((k==Parametric || b->drive()) && j==0) || (k==Amp && j<3);
            eq[j].setVisible(visible);
            eqLabels[j].setVisible(visible);
            if (!visible) continue;
            int x=graphic ? 308+j*72 : k==Amp ? 590+j*90 : 737;
            eqLabels[j].setBounds(x,16,72,28);
            eqLabels[j].setText(graphic ? String(centres[j])+" Hz" : String(k==Amp ? (j==0 ? "Bass dB" : j==1 ? "Mid dB" : "Treble dB") : b->drive() ? "Level dB" : "Q"),dontSendNotification);
            eq[j].setBounds(x,44,72,142);
            eq[j].setRange(k==Parametric ? .1 : b->drive() ? -60 : -18,k==Parametric ? 12 : 18,.1);
            eq[j].setDoubleClickReturnValue(true,k==Parametric ? 1 : 0);
            eq[j].setValue(k!=Parametric ? b->bands[j].load() : b->q.load(),dontSendNotification);
        }
        control.setRange(effects[k].low,effects[k].high,k==Pitch ? 1 : .01);
        control.setSkewFactor(k==Parametric ? .25 : 1.);
        control.setValue(b->value.load(),dontSendNotification);
        secondary.setVisible(*effects[k].second!=0);
        secondaryUnit.setText(effects[k].second,dontSendNotification);
        secondary.setRange(effects[k].min2,effects[k].max2,k==Parametric ? .1 : 1);
        secondary.setValue(b->extra.load(),dontSendNotification);
        off.setToggleState(b->bypass.load(),dontSendNotification);
        off.setVisible(true);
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
        slot=-1;
        inspecting=false;
        commit(std::move(next),0);
    }
    int hit(Point<int> point) const {
        for (int i=0;i<int(rows.size());++i) if (rect(i).contains(point)) return i;
        return -1;
    }
    void drop(Point<int> point) {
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
            slot=-1;
            inspecting=true;
            refresh(i);
            drag=i;
        } else {
            inspecting=false;
            slot=i;
            resized();
            routing.setViewPosition(jmax(0,rect(i).getCentreX()-routing.getWidth()/2),0);
            drawer.setViewPosition(0,0);
            repaint();
        }
    }
    static String filePattern(int kind) {
        return kind==Amp ? "*.nam" : "*.wav;*.aif;*.aiff;*.flac";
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
    void updateFiles(const Block& block) {
        bool show=inspecting && (block.k==Amp || block.k==Cab) && File::isAbsolutePath(block.path);
        files.setVisible(show);
        folder.setVisible(show);
        if (!show) return;
        File current(block.path);
        auto directory=current.getParentDirectory();
        folder.setText(String(block.k==Amp ? "NAM" : "IR")+"  /  "+directory.getFileName(),dontSendNotification);
        siblings=directory.findChildFiles(File::findFiles,false,filePattern(block.k));
        siblings.sort();
        files.updateContent();
        int row=siblings.indexOf(current);
        files.selectRow(row);
        if (row>=0) files.scrollToEnsureRowIsOnscreen(row);
        files.repaint();
    }
    void choose() {
        auto old=rows[index];
        chooser=std::make_unique<FileChooser>("Load capture or impulse",File{},filePattern(old->k));
        chooser->launchAsync(FileBrowserComponent::openMode|FileBrowserComponent::canSelectFiles,
            [safe=Component::SafePointer<Editor>(this),old](const FileChooser& fc) {
                auto file=fc.getResult();
                if (!safe || !file.existsAsFile()) return;
                safe->replaceCapture(old,file.getFullPathName(),false);
            });
    }
    void replaceCapture(Node old,const String& path,bool lite) {
                auto& proc=p;
                const ScopedLock lock(proc.edit);
                Chain next=proc.chain;
                auto it=std::find(next.begin(),next.end(),old);
                if (it==next.end()) return;
                auto b=std::make_shared<Block>(old->k);
                b->value=old->value.load();
                for (int j=0;j<3;++j) b->bands[j]=old->bands[j].load();
                b->bypass=old->bypass.load();
                b->path=path;
                b->lite=lite;
                b->copyCutoffs(*old);
                b->prepare(proc.rate);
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
        if (slot>=0) g.fillRoundedRectangle(8,76,226,float(getHeight()-84),10);
        g.setColour(Colours::lightgrey);
        g.setFont(uiFont(12.f));
        int w=getWidth();
        smoothText(g,"Oversampling",w-267,18,80,30,Justification::centredRight);
        if (slot>=0) smoothText(g,"ADD EFFECT",25,80,140,28,Justification::centredLeft);
        g.setColour(mint);
        g.setFont(uiFont(24.f));
        smoothText(g,"RIFFBOX",13,18,98,30,Justification::centredLeft);
        g.setFont(uiFont(14.f));
        g.setColour(Colour(0xffadb7c5));
        g.setFont(uiFont(13.f));
        smoothText(g,JucePlugin_VersionString,109,20,37,30,Justification::centredLeft);
        int span=(w-512)/2;
        int step=jlimit(7,13,(span-35)/10);
        bool showDb=span>=232;
        constexpr float thresholds[]={-60,-48,-36,-24,-18,-12,-9,-6,-3,0};
        for (int i=0;i<2;++i) {
            int x=242+i*span+(span-32-step*10-(showDb ? 70 : 0))/2;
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
            g.setColour(Colour(0xff17232c));
            g.fillEllipse(button);
            g.setColour(rows.fork(i) ? mint : Colour(0xffa4b9c9));
            g.drawEllipse(button,1);
            float x=button.getCentreX(), d=rows.fork(i) ? -1.f : 1.f;
            g.drawLine(x-6*d,centre,x-2*d,centre,1.6f);
            for (float y : {-5.f,5.f}) {
                g.drawLine(x-2*d,centre,x+3*d,centre+y,1.6f);
                g.drawLine(x+3*d,centre+y,x+7*d,centre+y,1.6f);
            }
        }
        for (int i=0;i<int(rows.size());++i) {
            auto box=rect(i);
            if (box.isEmpty() || !g.clipRegionIntersects(box.expanded(10))) continue;
            auto b=rows[i];
            if (!b) {
                auto outline=box.toFloat().reduced(14);
                g.setColour(Colour(0xff1c242d));
                g.fillRoundedRectangle(outline,10);
                if (grid.hovered==i) glow(g,outline,10,Colours::white);
                g.setColour(Colours::white);
                g.drawRoundedRectangle(outline,10,1.25f);
                g.setColour(i==slot || grid.hovered==i ? mint : Colour(0xff90a2b1));
                g.setFont(uiFont(26.f));
                smoothText(g,"+",box,Justification::centred);
                continue;
            }
            int k=b->k;
            Colour colour(k==Amp ? 0xffff912e : k==Cab ? 0xffff525b :
                b->isDelay() ? 0xff459bff : k==Pitch ? 0xffffd945 :
                b->isVerb() ? 0xff45dc88 : k==Graphic || k==Parametric ? 0xffb277ff :
                k>=Screamer && k<=TS9 ? 0xffff89b5 :
                k==Solid || k==Fet || k==Gate ? 0xffbdcedd :
                k==Input || k==Output ? Colours::lightgrey.getARGB() : 0xff4ed8ff);
            bool enabled=!b->bypass.load() && b->error.isEmpty();
            auto outline=box.toFloat().reduced(14);
            outline=outline.withSizeKeepingCentre(outline.getWidth()*1.05f,outline.getHeight()*1.05f);
            g.setColour(Colour(0xff14171d).interpolatedWith(colour,.06f));
            g.fillRoundedRectangle(outline,11);
            if (enabled && g.clipRegionIntersects(box.expanded(9))) glow(g,outline,11,colour);
            g.setColour(colour.withAlpha(enabled ? 1.f : .53f));
            g.drawRoundedRectangle(outline,11,inspecting && i==index ? 3.f : 1.5f);
            if (editable(i)) {
                auto badge=removeBounds(i).toFloat().reduced(1);
                g.setColour(Colour(0xff20242c));
                g.fillEllipse(badge);
                g.setColour(Colours::white);
                auto cross=badge.reduced(6);
                g.drawLine({cross.getTopLeft(),cross.getBottomRight()},1.6f);
                g.drawLine({cross.getTopRight(),cross.getBottomLeft()},1.6f);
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
            case Screamer: case Klon: case TS9:
                g.drawRoundedRectangle(3,1,18,22,3,2);
                for (int x=6;x<=16;x+=5) g.fillEllipse(float(x),4,3,3);
                g.setFont(uiFont(11.f));
                smoothText(g,k==Klon ? "K" : k==TS9 ? "9" : "S",4,8,16,14,Justification::centred);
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

