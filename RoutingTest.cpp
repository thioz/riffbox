#include <juce_audio_processors/juce_audio_processors.h>
#include <iostream>
#include <iomanip>

static int failure(int code,int line) {
    std::cerr << "RoutingTest.cpp:" << line << " failed check " << code << std::endl;
    return code;
}

int main() {
    juce::ScopedJuceInitialiser_GUI init;
    std::unique_ptr<juce::AudioProcessor> processor(createPluginFilter());
    processor->prepareToPlay(48000, 1024);
    juce::XmlElement state("Riffbox");
    state.setAttribute("columns", 4);
    auto insert = [&](int slot, int kind, double value) {
        auto* b = state.createNewChildElement("Block");
        b->setAttribute("slot", slot);
        b->setAttribute("kind", kind);
        b->setAttribute("value", value);
        b->setAttribute("extra", 0);
    };
    insert(0, 0, -6);
    insert(3, 2, 10);  // Lane A, 480 samples
    insert(4, 2, 15);  // Lane B, 720 samples
    insert(9, 12, -3);
    juce::MemoryBlock data;
    juce::AudioProcessor::copyXmlToBinary(state, data);
    processor->setStateInformation(data.getData(), int(data.getSize()));
    processor->getStateInformation(data);
    processor->setStateInformation(data.getData(), int(data.getSize()));
    juce::AudioBuffer<float> buffer(2, 1024);
    buffer.clear();
    buffer.setSample(0, 0, 1);
    juce::MidiBuffer midi;
    processor->processBlock(buffer, midi);
    for (int i=0; i<1024; ++i) {
        float expected = juce::Decibels::decibelsToGain(-9.f)
            * (i==0 ? 1.f : (i==480 || i==720 ? .19f : 0.f));
        if (!(std::abs(buffer.getSample(0,i)-expected)<1.e-5f) || buffer.getSample(1,i)!=0) {
            std::cerr << "Unexpected signal at sample " << i << " got " << buffer.getSample(0,i) << " expected " << expected << std::endl;
            return failure(1, __LINE__);
        }
    }
    std::unique_ptr<juce::AudioProcessorEditor> editor(processor->createEditor());
    if (!editor || editor->createComponentSnapshot(editor->getLocalBounds()).isNull()) return failure(2, __LINE__);
    auto clickGrid=[&](int x,int y,int clicks=1) {
        auto* target=editor->getComponentAt(x,y);
        if (!target) return;
        auto pos=target->getLocalPoint(editor.get(),juce::Point<int>(x,y)).toFloat();
        auto now=juce::Time::getCurrentTime();
        juce::MouseEvent event(juce::Desktop::getInstance().getMainMouseSource(),
            pos,juce::ModifierKeys::leftButtonModifier,1,0,0,0,0,target,target,now,pos,now,clicks,false);
        if (!clicks) target->mouseMove(event);
        else if (clicks==2) target->mouseDoubleClick(event);
        else target->mouseDown(event);
    };
    auto snapshot=[&](juce::String name) {
        auto image=editor->createComponentSnapshot(editor->getLocalBounds());
        if (juce::SystemStats::getEnvironmentVariable("RIFFBOX_PREVIEW","").isNotEmpty()) {
            juce::FileOutputStream stream(juce::File::getCurrentWorkingDirectory().getChildFile(name+".png"));
            stream.setPosition(0);
            stream.truncate();
            juce::PNGImageFormat().writeImageToStream(image,stream);
        }
        return !image.isNull();
    };
    editor->setVisible(true);
    // Display the full-scale test impulse and the attenuated output.
    juce::Thread::sleep(60);
    juce::Timer::callPendingTimersSynchronously();
    editor->setSize(740,480);
    if (!snapshot("compact")) return failure(18, __LINE__);
    editor->setSize(1100,620);
    auto halo=[&](int x,int y) {
        // Average the glow outside the top edge across several raster rows.
        auto image=editor->createComponentSnapshot(editor->getLocalBounds());
        int light=0;
        for (int dy=-4;dy<=0;++dy)
            for (int dx=-10;dx<=10;++dx) {
                auto pixel=image.getPixelAt(x+dx,y+dy);
                light+=pixel.getRed()+pixel.getGreen()+pixel.getBlue();
            }
        return light;
    };
    auto idle=halo(179,175);
    clickGrid(179,200,0);
    if (halo(179,175)<=idle || !snapshot("glow")) return failure(14, __LINE__);
    clickGrid(285,140,0);
    if (halo(179,175)!=idle) return failure(15, __LINE__);
    auto active=halo(285,114);
    clickGrid(285,140,2);
    if (halo(285,114)>=active) return failure(16, __LINE__);
    clickGrid(285,140,2);
    if (halo(285,114)!=active) return failure(17, __LINE__);
    auto closeIdle=halo(310,105);
    clickGrid(310,115,0);
    if (halo(310,105)<=closeIdle || !snapshot("close-hover")) return failure(52, __LINE__);
    clickGrid(285,140,0);
    if (halo(310,105)!=closeIdle) return failure(53, __LINE__);
    clickGrid(179,200);
    auto* header=dynamic_cast<juce::TextButton*>(editor->getComponentAt(95,133));
    auto* drive=dynamic_cast<juce::TextButton*>(editor->getComponentAt(95,165));
    if (!header || !drive || drive->getButtonText()!="DRIVE" || header->getToggleState()) return failure(37, __LINE__);
    header->setToggleState(true,juce::sendNotificationSync);
    auto* choice=dynamic_cast<juce::TextButton*>(editor->getComponentAt(95,165));
    if (!snapshot("drawer") || !choice || choice->getButtonText()!="NAM") return failure(9, __LINE__);
    header->setToggleState(false,juce::sendNotificationSync);
    if (choice->isVisible() || editor->getComponentAt(95,165)!=drive) return failure(38, __LINE__);
    header->setToggleState(true,juce::sendNotificationSync);
    choice->onClick();
    auto* close=dynamic_cast<juce::TextButton*>(editor->getComponentAt(1056,368));
    if (!close || !snapshot("amp")) return failure(10, __LINE__);
    close->onClick();
    if (close->isVisible()) return failure(11, __LINE__);
    clickGrid(179,200);
    if (!close->isVisible()) return failure(12, __LINE__);
    clickGrid(179,258);
    if (close->isVisible()) return failure(13, __LINE__);
    clickGrid(204,175);
    processor->getStateInformation(data);
    auto removed=juce::AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()));
    if (!removed || removed->getNumChildElements()!=4) return failure(39, __LINE__);
    auto* menu=dynamic_cast<juce::TextButton*>(editor->getComponentAt(33,94));
    if (!menu || menu->getButtonText()!="Component library" || !snapshot("chain")) return failure(54,__LINE__);
    menu->onClick();
    if (editor->getComponentAt(95,165)!=choice) return failure(55,__LINE__);
    auto dragFromLibrary=[&](int x,int y,bool release) {
        juce::Component* source=choice;
        auto pos=source->getLocalPoint(editor.get(),juce::Point<int>(x,y)).toFloat();
        auto now=juce::Time::getCurrentTime();
        juce::MouseEvent event(juce::Desktop::getInstance().getMainMouseSource(),
            pos,juce::ModifierKeys::leftButtonModifier,1,0,0,0,0,source,source,now,{70,15},now,1,true);
        if (release) source->mouseUp(event);
        else source->mouseDrag(event);
    };
    dragFromLibrary(509,140,false);
    dragFromLibrary(509,140,true);
    processor->getStateInformation(data);
    auto unchanged=juce::AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()));
    if (!unchanged || !unchanged->isEquivalentTo(removed.get(),false)) return failure(56,__LINE__);
    auto beforeDrop=halo(615,175);
    dragFromLibrary(615,200,false);
    if (halo(615,175)<=beforeDrop || !snapshot("drag")) return failure(57,__LINE__);
    dragFromLibrary(615,200,true);
    processor->getStateInformation(data);
    auto added=juce::AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()));
    if (!added || added->getNumChildElements()!=5 || added->getChildElement(3)->getIntAttribute("slot")!=5
        || added->getChildElement(3)->getIntAttribute("kind")!=1 || !menu->isVisible()) return failure(58,__LINE__);
    menu->onClick();
    dragFromLibrary(456,140,false);
    dragFromLibrary(456,140,true);
    processor->getStateInformation(data);
    auto shifted=juce::AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()));
    if (shifted->getStringAttribute("layout")!="sfcss"
        || shifted->getChildElement(1)->getIntAttribute("kind")!=1
        || shifted->getChildElement(2)->getIntAttribute("slot")!=4
        || shifted->getChildElement(3)->getIntAttribute("slot")!=5
        || shifted->getChildElement(3)->getIntAttribute("kind")!=2) return failure(84,__LINE__);
    editor.reset();

    // A mono 16-bit WAV with its only nonzero tap at sample 8.
    juce::TemporaryFile impulse(".wav");
    {
        juce::FileOutputStream wav(impulse.getFile());
        wav.write("RIFF",4); wav.writeInt(36+128); wav.write("WAVEfmt ",8);
        wav.writeInt(16); wav.writeShort(1); wav.writeShort(1);
        wav.writeInt(48000); wav.writeInt(96000); wav.writeShort(2); wav.writeShort(16);
        wav.write("data",4); wav.writeInt(128);
        for (int i=0;i<64;++i) wav.writeShort(i==8 ? 16384 : 0);
    }
    state.deleteAllChildElements();
    state.setAttribute("layout","ssss");
    insert(1,11,0);
    state.getFirstChildElement()->setAttribute("file",impulse.getFile().getFullPathName());
    juce::AudioProcessor::copyXmlToBinary(state,data);
    processor->setStateInformation(data.getData(),int(data.getSize()));
    auto irPeak=[&] {
        buffer.clear();
        buffer.setSample(0,0,1);
        processor->processBlock(buffer,midi);
        if (std::abs(buffer.getSample(0,0))>1.e-5f) return -1.f;
        return buffer.getSample(0,8);
    };
    float unity=irPeak();
    if (!(unity>0)) return failure(24, __LINE__);
    editor.reset(processor->createEditor());
    editor->setVisible(true);
    clickGrid(179,200);
    auto* overlay=dynamic_cast<juce::Slider*>(editor->getComponentAt(160,182));
    auto* level=dynamic_cast<juce::Slider*>(editor->getComponentAt(627,480));
    if (!overlay || !level) return failure(25, __LINE__);
    auto* hp=dynamic_cast<juce::Slider*>(editor->getComponentAt(781,480));
    auto* lp=dynamic_cast<juce::Slider*>(editor->getComponentAt(935,480));
    if (!hp || !lp || hp->getValue()!=0 || lp->getValue()!=20000) return failure(34, __LINE__);
    overlay->setValue(-6,juce::sendNotificationSync);
    // JUCE snaps to 0.01 dB steps. A fused multiply-add can round a step
    // differently from separate multiplication and addition on another CPU.
    auto checkLevel=[&](double expected) {
        const double gridDb=overlay->getValue(), inspectorDb=level->getValue();
        if (std::abs(gridDb-expected)<1.e-9 && std::abs(inspectorDb-expected)<1.e-9) return true;
        std::cerr << std::setprecision(17) << "Cabinet level expected " << expected
                  << " dB, grid " << gridDb << ", inspector " << inspectorDb << std::endl;
        return false;
    };
    if (!checkLevel(-6)) return failure(26, __LINE__);
    const float measured=irPeak()/unity;
    const float expectedGain=juce::Decibels::decibelsToGain(-6.f);
    if (!(std::abs(measured-expectedGain)<=.001f)) {
        std::cerr << "Cabinet gain expected " << expectedGain << ", measured " << measured
                  << ", reference tap " << unity << std::endl;
        return failure(49, __LINE__);
    }
    level->setValue(-60,juce::sendNotificationSync);
    if (!checkLevel(-60) || irPeak()!=0) return failure(27, __LINE__);
    level->setValue(0,juce::sendNotificationSync);
    auto toneLevel=[&](float hz) {
        for (int j=0;j<3;++j) {
            buffer.clear();
            for (int i=0;i<1024;++i)
                buffer.setSample(0,i,std::sin(juce::MathConstants<float>::twoPi*hz*(j*1024+i)/48000.f));
            processor->processBlock(buffer,midi);
        }
        return buffer.getRMSLevel(0,0,1024);
    };
    float bass=toneLevel(100), treble=toneLevel(10000);
    hp->setValue(1000,juce::sendNotificationSync);
    lp->setValue(2000,juce::sendNotificationSync);
    if (!(toneLevel(100)<bass*.03f && toneLevel(10000)<treble*.06f && toneLevel(1500)>bass*.5f)) return failure(35, __LINE__);
    processor->getStateInformation(data);
    auto filtered=juce::AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()));
    auto* cab=filtered->getChildElement(1);
    if (cab->getIntAttribute("highPass")!=1000 || cab->getIntAttribute("lowPass")!=2000) return failure(36, __LINE__);
    hp->setValue(0,juce::sendNotificationSync);
    lp->setValue(20000,juce::sendNotificationSync);
    clickGrid(126,200);
    clickGrid(338,200);
    clickGrid(179,140);
    if (!snapshot("fork")) return failure(28, __LINE__);
    processor->getStateInformation(data);
    auto forks=juce::AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()));
    if (forks->getStringAttribute("layout")!="fsfs") return failure(29, __LINE__);
    editor.reset();
    processor->setStateInformation(data.getData(),int(data.getSize()));
    buffer.clear();
    buffer.setSample(0,0,1);
    processor->processBlock(buffer,midi);
    if (std::abs(buffer.getSample(0,0)-.5f)>.001f || std::abs(buffer.getSample(0,8)-unity*.5f)>.001f) return failure(30, __LINE__);
    float reference=0;
    for (int power=0;power<=3;++power) {
        state.setAttribute("stages",power);
        juce::AudioProcessor::copyXmlToBinary(state,data);
        processor->setStateInformation(data.getData(),int(data.getSize()));
        float rms=toneLevel(1500);
        if (!power) reference=rms;
        if (!(reference>0 && std::abs(rms/reference-1)<.01f)) {
            std::cerr << "Cabinet RMS at " << (1<<power) << "x: " << rms << " vs " << reference << std::endl;
            return failure(40, __LINE__);
        }
    }
    state.setAttribute("stages",0);
    state.setAttribute("layout","fsss");
    insert(2,11,-6);
    state.getChildElement(1)->setAttribute("file",impulse.getFile().getFullPathName());
    juce::AudioProcessor::copyXmlToBinary(state,data);
    processor->setStateInformation(data.getData(),int(data.getSize()));
    if (std::abs(irPeak()/unity-.5f*(1+juce::Decibels::decibelsToGain(-6.f)))>.001f) return failure(31, __LINE__);
    editor.reset(processor->createEditor());
    editor->setVisible(true);
    clickGrid(179,260);
    if (!snapshot("blend")) return failure(32, __LINE__);
    clickGrid(126,200);
    processor->getStateInformation(data);
    auto serial=juce::AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()));
    if (serial->getStringAttribute("layout")!="sssss" || serial->getNumChildElements()!=4
        || serial->getChildElement(2)->getIntAttribute("slot")!=3) return failure(33, __LINE__);
    editor.reset();
    state.removeAttribute("layout");

    // Exercise every 0.1.1 block over enough audio for echoes and reverb tails.
    for (int kind=13;kind<=25;++kind) {
        state.deleteAllChildElements();
        auto* effect=state.createNewChildElement("Block");
        effect->setAttribute("kind",kind);
        effect->setAttribute("slot",1);
        if (kind==17) {
            effect->setAttribute("extra",6);
            effect->setAttribute("q",2.5);
        }
        if (kind==18) effect->setAttribute("band5",6);
        juce::AudioProcessor::copyXmlToBinary(state,data);
        processor->setStateInformation(data.getData(),int(data.getSize()));
        processor->getStateInformation(data);
        auto saved=juce::AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()));
        auto* node=saved ? saved->getChildElement(1) : nullptr;
        if (!node || node->getIntAttribute("kind")!=kind
            || (kind==17 && node->getDoubleAttribute("q")!=2.5)
            || (kind==18 && node->getDoubleAttribute("band5")!=6)) return failure(3, __LINE__);
        processor->setStateInformation(data.getData(),int(data.getSize()));
        double difference=0;
        for (int n=0;n<32;++n) {
            buffer.clear();
            for (int i=0;i<1024;++i)
                buffer.setSample(0,i,.6f*std::sin(float(n*1024+i)*.13f));
            juce::AudioBuffer<float> dry(buffer);
            processor->processBlock(buffer,midi);
            for (int i=0;i<1024;++i) {
                for (int c=0;c<2;++c)
                    if (!std::isfinite(buffer.getSample(c,i))) return failure(4, __LINE__);
                difference+=std::abs(buffer.getSample(0,i)-dry.getSample(0,i));
            }
        }
        if (difference<.01) {
            std::cerr << "Unchanged audio for block " << kind << std::endl;
            return failure(5, __LINE__);
        }
    }
    for (auto file : {"lstm.nam","wavenet.nam","A2.nam"}) {
        state.deleteAllChildElements();
        insert(1,1,0);
        state.getFirstChildElement()->setAttribute("file",juce::String(NAM_EXAMPLES)+file);
        juce::AudioProcessor::copyXmlToBinary(state,data);
        processor->setStateInformation(data.getData(),int(data.getSize()));
        for (double rate : {48000.,44100.}) {
            processor->prepareToPlay(rate,1024);
            buffer.clear();
            for (int i=0;i<1024;++i) buffer.setSample(0,i,.1f*std::sin(.1f*i));
            juce::AudioBuffer<float> dry(buffer);
            processor->processBlock(buffer,midi);
            float delta=0;
            for (int i=0;i<1024;++i)
                delta+=std::abs(buffer.getSample(0,i)-dry.getSample(0,i));
            if (!(delta>.01f && std::isfinite(delta) && buffer.getMagnitude(0,0,1024)>0)) {
                std::cerr << "NAM processing failed for " << file << " at " << rate << std::endl;
                return failure(6, __LINE__);
            }
        }
    }
    state.deleteAllChildElements();
    // The last capture is A2. Switch its actual editor control and restore Lite.
    processor->prepareToPlay(48000,1024);
    editor.reset(processor->createEditor());
    editor->setVisible(true);
    clickGrid(179,200);
    auto* selector=dynamic_cast<juce::ToggleButton*>(editor->getComponentAt(430,558));
    if (!selector || selector->getToggleState()) return failure(19, __LINE__);
    auto renderCapture=[&] {
        juce::AudioBuffer<float> audio(2,1024);
        audio.clear();
        for (int i=0;i<1024;++i) audio.setSample(0,i,.1f*std::sin(.1f*i));
        processor->processBlock(audio,midi);
        return audio;
    };
    auto full=renderCapture();
    selector->setToggleState(true,juce::sendNotificationSync);
    if (!selector->getToggleState()) return failure(50, __LINE__);
    selector->setToggleState(false,juce::sendNotificationSync);
    processor->getStateInformation(data);
    auto fullPreset=juce::AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()));
    if (!fullPreset || fullPreset->getChildElement(1)->getBoolAttribute("lite")) return failure(51, __LINE__);
    selector->setToggleState(true,juce::sendNotificationSync);
    auto lite=renderCapture();
    editor->setSize(1375,775);
    if (!snapshot("a2")) return failure(20, __LINE__);
    editor.reset();
    processor->getStateInformation(data);
    auto preset=juce::AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()));
    if (!preset || !preset->getChildElement(1)->getBoolAttribute("lite")) return failure(21, __LINE__);
    processor->setStateInformation(data.getData(),int(data.getSize()));
    auto restored=renderCapture();
    float difference=0;
    for (int i=0;i<1024;++i) {
        difference+=std::abs(full.getSample(0,i)-lite.getSample(0,i));
        if (!(std::abs(restored.getSample(0,i)-lite.getSample(0,i))<1.e-5f)) return failure(22, __LINE__);
    }
    if (!(difference>.001f && lite.getMagnitude(0,0,1024)>0)) return failure(23, __LINE__);
    state.setAttribute("mono",1);
    for (int power=0;power<=3;++power) {
        state.setAttribute("stages",power);
        juce::AudioProcessor::copyXmlToBinary(state,data);
        processor->setStateInformation(data.getData(),int(data.getSize()));
        processor->getStateInformation(data);
        auto saved=juce::AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()));
        if (!saved || !saved->getBoolAttribute("mono") || saved->getIntAttribute("stages",-1)!=power
            || (processor->getLatencySamples()>0)!=(power>0)) return failure(7, __LINE__);
        buffer.clear();
        for (int i=0;i<1024;++i) buffer.setSample(1,i,.5f);
        processor->processBlock(buffer,midi);
        for (int i=900;i<1024;++i)
            for (int c=0;c<2;++c)
                if (!(std::abs(buffer.getSample(c,i)-.25f)<.001f)) return failure(8, __LINE__);
    }
    state.setAttribute("mono",0);
    state.setAttribute("stages",0);
    state.setAttribute("layout","ssss");
    auto restore=[&] {
        juce::AudioProcessor::copyXmlToBinary(state,data);
        processor->setStateInformation(data.getData(),int(data.getSize()));
    };
    {
        state.deleteAllChildElements();
        insert(1,17,1000);
        auto* eq=state.getFirstChildElement();
        eq->setAttribute("eqVersion",2);
        auto band=[&](int id,int hz,double gain) {
            auto* x=eq->createNewChildElement("Band");
            x->setAttribute("id",id);
            x->setAttribute("hz",hz);
            x->setAttribute("gain",gain);
            x->setAttribute("active",true);
            return x;
        };
        auto measureEQ=[&](double sr,double hz) {
            double input=0,output=0;
            for (int j=0;j<20;++j) {
                for (int i=0;i<1024;++i) {
                    float y=.1f*float(std::sin(juce::MathConstants<double>::twoPi*hz*(j*1024+i)/sr));
                    buffer.setSample(0,i,y);
                    buffer.setSample(1,i,-y);
                    if (j>=12) input+=y*y;
                }
                processor->processBlock(buffer,midi);
                for (int i=0;i<1024;++i) {
                    float y=buffer.getSample(0,i);
                    if (!std::isfinite(y) || y!=-buffer.getSample(1,i)) return 999.;
                    if (j>=12) output+=y*y;
                }
            }
            return 10*std::log10(output/input);
        };
        for (double sr : {44100.,48000.,96000.,192000.}) {
            processor->prepareToPlay(sr,1024);
            for (int id : {0,5}) for (int slope=1;slope<=4;++slope) {
                eq->deleteAllChildElements();
                band(id,1000,0)->setAttribute("slope",slope);
                restore();
                double cutoff=measureEQ(sr,1000);
                double stop=measureEQ(sr,id==0 ? 500 : 2000);
                double pass=measureEQ(sr,id==0 ? 5000 : 200);
                if (!(std::abs(cutoff+3.01)<.06 && stop<-12*slope+.1 && std::abs(pass)<.1)) {
                    std::cerr << "EQ " << id << " at " << sr << " slope " << slope*12
                              << " cutoff " << cutoff << " stop " << stop << " pass " << pass << std::endl;
                    return failure(89,__LINE__);
                }
            }
        }
        processor->prepareToPlay(48000,1024);
        eq->deleteAllChildElements();
        for (int i=1;i<=4;++i) band(i,1000,1.5);
        restore();
        if (std::abs(measureEQ(48000,1000)-6)>.02) return failure(90,__LINE__);
        eq->deleteAllChildElements();
        band(0,100,0)->setAttribute("slope",2);
        band(1,180,3)->setAttribute("type",1);
        band(2,450,-5)->setAttribute("q",1.5);
        band(3,2400,4);
        band(4,5800,-2)->setAttribute("type",2);
        band(5,9000,0)->setAttribute("slope",3);
        restore();
        processor->getStateInformation(data);
        processor->setStateInformation(data.getData(),int(data.getSize()));
        if (measureEQ(48000,50)>-19 || measureEQ(48000,18000)>-35) return failure(91,__LINE__);
        editor.reset(processor->createEditor());
        editor->setVisible(true);
        clickGrid(179,200);
        if (!snapshot("parametric")) return failure(92,__LINE__);
        auto* expand=dynamic_cast<juce::TextButton*>(editor->getComponentAt(1000,346));
        if (!expand || expand->getButtonText()!="Expand") return failure(98,__LINE__);
        juce::MemoryBlock before,after;
        processor->getStateInformation(before);
        expand->onClick();
        if (editor->getComponentAt(1000,82)!=expand || expand->getButtonText()!="Collapse"
            || !snapshot("parametric-expanded")) return failure(99,__LINE__);
        expand->onClick();
        processor->getStateInformation(after);
        if (editor->getComponentAt(1000,346)!=expand || before!=after) return failure(100,__LINE__);
        for (int x : {54,1034}) {
            auto* toggle=dynamic_cast<juce::ToggleButton*>(editor->getComponentAt(x,503));
            if (!toggle || !toggle->getToggleState()) return failure(93,__LINE__);
            toggle->setToggleState(false,juce::sendNotificationSync);
        }
        if (measureEQ(48000,50)<1 || measureEQ(48000,18000)<-4) return failure(94,__LINE__);
        editor.reset();
    }
    {
        state.deleteAllChildElements();
        insert(1,18,0);
        insert(3,19,45);
        restore();
        editor.reset(processor->createEditor());
        editor->setVisible(true);
        clickGrid(179,200);
        for (int j=0;j<10;++j) {
            auto* slider=dynamic_cast<juce::Slider*>(editor->getComponentAt(364+j*72,480));
            if (!slider || slider->getSliderStyle()!=juce::Slider::LinearVertical) return failure(95,__LINE__);
        }
        if (!snapshot("graphic-eq")) return failure(96,__LINE__);
        clickGrid(285,200);
        auto* levelKnob=dynamic_cast<juce::Slider*>(editor->getComponentAt(810,480));
        if (!levelKnob || levelKnob->getSliderStyle()!=juce::Slider::RotaryHorizontalVerticalDrag)
            return failure(97,__LINE__);
        editor.reset();
    }
    for (int kind : {2,3,22,23,4,5,6,24,25,29,30}) {
        bool delay=kind==2 || kind==3 || kind==22 || kind==23 || kind==29 || kind==30;
        for (int mix : {0,100}) {
            state.deleteAllChildElements();
            insert(1,kind,delay ? 50 : mix);
            if (delay) state.getFirstChildElement()->setAttribute("mix",mix);
            restore();
            processor->getStateInformation(data);
            auto saved=juce::AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()));
            if (saved->getChildElement(1)->getIntAttribute(delay ? "mix" : "value",-1)!=mix)
                return failure(41,__LINE__);
            processor->setStateInformation(data.getData(),int(data.getSize()));
            float tail=0;
            for (int chunk=0;chunk<6;++chunk) {
                buffer.clear();
                if (!chunk) buffer.setSample(0,0,1);
                processor->processBlock(buffer,midi);
                if (!chunk) {
                    if (std::abs(buffer.getSample(0,0)-(mix ? 0.f : 1.f))>.0001f) return failure(42,__LINE__);
                    buffer.setSample(0,0,0);
                }
                if (kind==2 && mix && chunk==2 && buffer.getSample(0,352)!=1) return failure(43,__LINE__);
                tail+=buffer.getMagnitude(0,1024);
            }
            if (mix ? !(tail>.0001f) : tail!=0) return failure(44,__LINE__);
        }
    }
    for (int kind : {29,30}) {
        state.deleteAllChildElements();
        insert(1,kind,50);
        auto* delay=state.getFirstChildElement();
        delay->setAttribute("mix",100);
        delay->setAttribute("space",60);
        restore();
        processor->getStateInformation(data);
        processor->setStateInformation(data.getData(),int(data.getSize()));
        float stereoTail=0;
        for (int j=0;j<24;++j) {
            buffer.clear();
            if (!j) buffer.setSample(0,0,1);
            processor->processBlock(buffer,midi);
            if (j<2 && buffer.getMagnitude(0,1024)!=0) return failure(101,__LINE__);
            if (j==2 && std::abs(buffer.getSample(0,352)-.4f)>.0001f) return failure(102,__LINE__);
            if (j>6) stereoTail+=buffer.getMagnitude(1,0,1024);
        }
        if (!(stereoTail>.001f)) return failure(103,__LINE__);
        editor.reset(processor->createEditor());
        editor->setVisible(true);
        clickGrid(179,200);
        auto* space=dynamic_cast<juce::Slider*>(editor->getComponentAt(950,480));
        if (!space || space->getValue()!=60 || !snapshot(kind==29 ? "hall-delay" : "mind-hall-delay"))
            return failure(104,__LINE__);
        editor.reset();
    }
    for (int kind : {26,27,28}) {
        state.deleteAllChildElements();
        insert(1,kind,kind==28 ? 6 : 45);
        restore();
        buffer.clear();
        for (int i=0;i<1024;++i) buffer.setSample(0,i,.1f*std::sin(.1f*i));
        processor->processBlock(buffer,midi);
        float peak=buffer.getMagnitude(0,0,1024);
        if (!(peak>.01f && peak<1) || buffer.getMagnitude(1,0,1024)!=0
            || (kind==28 && std::abs(peak-.1f*juce::Decibels::decibelsToGain(6.f))>.0001f))
            return failure(85,__LINE__);
    }
    state.deleteAllChildElements();
    insert(1,26,45);
    insert(3,27,45);
    insert(5,28,6);
    restore();
    editor.reset(processor->createEditor());
    editor->setVisible(true);
    clickGrid(179,200);
    auto* volume=dynamic_cast<juce::Slider*>(editor->getComponentAt(810,480));
    if (!volume || volume->getSliderStyle()!=juce::Slider::RotaryHorizontalVerticalDrag || !snapshot("drive"))
        return failure(86,__LINE__);
    auto* grid=editor->getComponentAt(391,200);
    clickGrid(391,200);
    auto now=juce::Time::getCurrentTime();
    auto destination=grid->getLocalPoint(editor.get(),juce::Point<int>(232,200)).toFloat();
    grid->mouseUp(juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),
        destination,juce::ModifierKeys::leftButtonModifier,1,0,0,0,0,grid,grid,now,{371,124},now,1,true));
    processor->getStateInformation(data);
    auto reordered=juce::AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()));
    if (reordered->getChildElement(2)->getIntAttribute("kind")!=28
        || reordered->getChildElement(3)->getIntAttribute("kind")!=27) return failure(87,__LINE__);
    editor.reset();
    juce::TemporaryFile folder;
    auto root=folder.getFile();
    auto modelsDir=root.getChildFile("models"), impulsesDir=root.getChildFile("impulses");
    if (modelsDir.createDirectory().failed() || impulsesDir.createDirectory().failed()) return failure(45,__LINE__);
    for (auto name : {"a.wav","b.wav","a.nam","b.nam"}) {
        auto source=juce::String(name).endsWith(".wav") ? impulse.getFile()
            : juce::File(juce::String(NAM_EXAMPLES)+(name[0]=='a' ? "lstm.nam" : "wavenet.nam"));
        if (!source.copyFileTo((juce::String(name).endsWith(".wav") ? impulsesDir : modelsDir).getChildFile(name))) return failure(46,__LINE__);
    }
    for (int kind : {1,11}) {
        auto dir=kind==1 ? modelsDir : impulsesDir;
        state.deleteAllChildElements();
        insert(1,kind,-3);
        auto path=[&](juce::String base) { return dir.getChildFile(base+(kind==1 ? ".nam" : ".wav")).getFullPathName(); };
        restore();
        editor.reset(processor->createEditor());
        editor->setVisible(true);
        auto* target=editor->getComponentAt(179,200)->findParentComponentOfClass<juce::FileDragAndDropTarget>();
        juce::StringArray match{path("a")}, wrong{(kind==1 ? impulsesDir : modelsDir).getChildFile(kind==1 ? "b.wav" : "b.nam").getFullPathName()};
        if (!target || !target->isInterestedInFileDrag(match) || target->isInterestedInFileDrag(wrong))
            return failure(59,__LINE__);
        target->fileDragEnter(match,179,200);
        target->filesDropped(match,179,200);
        target->filesDropped(wrong,179,200);
        target->filesDropped({path("b")},285,200);
        processor->getStateInformation(data);
        auto dropped=juce::AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()));
        if (dropped->getChildElement(1)->getStringAttribute("file")!=path("a")) return failure(60,__LINE__);
        if (kind==1) {
            for (int x : {698,798,898}) {
                auto* toneKnob=dynamic_cast<juce::Slider*>(editor->getComponentAt(x,480));
                if (!toneKnob || toneKnob->getSliderStyle()!=juce::Slider::RotaryHorizontalVerticalDrag)
                    return failure(82,__LINE__);
            }
            auto* pan=dynamic_cast<juce::Slider*>(editor->getComponentAt(998,480));
            if (!pan || pan->getValue()!=0) return failure(61,__LINE__);
            for (int position : {-100,100}) {
                pan->setValue(position,juce::sendNotificationSync);
                for (int i=0;i<1024;++i)
                    for (int c=0;c<2;++c) buffer.setSample(c,i,.1f*std::sin(.1f*i));
                processor->processBlock(buffer,midi);
                int active=position<0 ? 0 : 1;
                if (!(buffer.getMagnitude(active,512,512)>0) || buffer.getMagnitude(1-active,512,512)!=0)
                    return failure(62,__LINE__);
            }
            pan->setValue(-35,juce::sendNotificationSync);
        }
        auto* info=dynamic_cast<juce::Label*>(editor->getComponentAt(420,434));
        if (!info || !info->getText().containsIgnoreCase(kind==1 ? "LSTM" : "mono"))
            return failure(83,__LINE__);
        auto* row=editor->getComponentAt(280,458);
        auto* list=row ? row->findParentComponentOfClass<juce::ListBox>() : nullptr;
        if (!list || list->getListBoxModel()->getNumRows()!=2) return failure(47,__LINE__);
        clickGrid(280,458,2);
        processor->getStateInformation(data);
        auto saved=juce::AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()));
        auto* block=saved->getChildElement(1);
        if (kind==1 && block->getIntAttribute("pan")!=-35) return failure(63,__LINE__);
        if (block->getStringAttribute("file")!=path("b") || block->getDoubleAttribute("value")!=-3
            || list->getSelectedRow()!=1 || !snapshot(kind==1 ? "models" : "impulses")) return failure(48,__LINE__);
        target->filesDropped(match,280,453);
        if (list->getSelectedRow()!=0) return failure(64,__LINE__);
        editor.reset();
        processor->setStateInformation(data.getData(),int(data.getSize()));
        processor->getStateInformation(data);
        auto recalled=juce::AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()));
        if (kind==1 && recalled->getChildElement(1)->getIntAttribute("pan")!=-35) return failure(65,__LINE__);
    }
    for (int kind : {1,11}) {
        state.deleteAllChildElements();
        insert(1,kind,0);
        restore();
        editor.reset(processor->createEditor());
        editor->setVisible(true);
        clickGrid(179,200);
        auto* heading=dynamic_cast<juce::Label*>(editor->getComponentAt(200,406));
        if (!heading || !heading->getText().endsWith(kind==1 ? "models" : "impulses"))
            return failure(88,__LINE__);
        editor.reset();
    }
    root.deleteRecursively();
    state.deleteAllChildElements();
    restore();
    editor.reset(processor->createEditor());
    editor->setVisible(true);
    auto* doubler=dynamic_cast<juce::TextButton*>(editor->getComponentAt(808,33));
    auto* inputSelector=dynamic_cast<juce::ComboBox*>(editor->getComponentAt(222,33));
    if (!doubler || !inputSelector || doubler->getToggleState() || !inputSelector->isEnabled())
        return failure(77,__LINE__);
    doubler->setToggleState(true,juce::sendNotificationSync);
    if (inputSelector->isEnabled()) return failure(78,__LINE__);
    processor->getStateInformation(data);
    processor->prepareToPlay(48000,1024);
    buffer.clear();
    for (int c=0;c<2;++c) buffer.setSample(c,0,1);
    processor->processBlock(buffer,midi);
    if (buffer.getSample(0,0)!=1 || buffer.getMagnitude(1,0,810)!=0
        || buffer.getMagnitude(1,810,214)<.4f) return failure(79,__LINE__);
    doubler->setToggleState(false,juce::sendNotificationSync);
    if (!inputSelector->isEnabled()) return failure(80,__LINE__);
    processor->setStateInformation(data.getData(),int(data.getSize()));
    processor->getStateInformation(data);
    if (!juce::AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()))->getBoolAttribute("doubler"))
        return failure(81,__LINE__);
    restore();
    auto* fork=dynamic_cast<juce::TextButton*>(editor->getComponentAt(259,33));
    if (!fork || fork->getButtonText()!="Tuner") return failure(66,__LINE__);
    fork->onClick();
    auto* mute=dynamic_cast<juce::ToggleButton*>(editor->getComponentAt(370,470));
    auto* closeTuner=dynamic_cast<juce::TextButton*>(editor->getComponentAt(772,207));
    if (!mute || !closeTuner || !mute->getToggleState()) return failure(67,__LINE__);
    auto tone=[&](double rate,double hz) {
        float peak=0;
        for (int j=0;j*1024<rate*.2;++j) {
            buffer.clear();
            for (int i=0;i<1024;++i)
                buffer.setSample(1,i,.4f*float(std::sin(juce::MathConstants<double>::twoPi*hz*(j*1024+i)/rate)));
            processor->processBlock(buffer,midi);
            peak=std::max(peak,buffer.getMagnitude(0,1024));
        }
        return peak;
    };
    for (auto rate : {44100.,96000.,48000.}) {
        processor->prepareToPlay(rate,1024);
        for (int cents : {-22,7,0}) {
            double base=rate==44100 ? 82.406889 : rate==96000 ? 440 : 110;
            if (tone(rate,base*std::exp2(cents/1200.))!=0) return failure(68,__LINE__);
            auto* popup=mute->getParentComponent();
            auto previous=popup->getName();
            // Wait for the next distinct reading even on a busy CI runner.
            for (int attempt=0;attempt<100 && popup->getName()==previous;++attempt) {
                juce::Thread::sleep(10);
                juce::Timer::callPendingTimersSynchronously();
            }
            auto reading=popup->getName();
            if (!reading.startsWith(rate==44100 ? "E2 " : rate==96000 ? "A4 " : "A2 ")
                || std::abs(reading.fromFirstOccurrenceOf(" ",false,false).getDoubleValue()-cents)>.5) {
                std::cerr << "Tuner at " << rate << " Hz: " << reading << ", expected " << cents << " cents\n";
                return failure(69,__LINE__);
            }
            if (rate==48000 && !snapshot(cents<0 ? "flat" : cents>0 ? "sharp" : "tuner")) return failure(70,__LINE__);
        }
    }
    mute->setToggleState(false,juce::sendNotificationSync);
    if (tone(48000,440)<.39f) return failure(71,__LINE__);
    closeTuner->onClick();
    fork->onClick();
    if (!mute->getToggleState() || tone(48000,440)!=0) return failure(72,__LINE__);
    closeTuner->onClick();
    if (tone(48000,440)<.39f) return failure(73,__LINE__);
    fork->onClick();
    editor->setVisible(false);
    if (tone(48000,440)<.39f) return failure(75,__LINE__);
    editor->setVisible(true);
    fork->onClick();
    if (tone(48000,440)!=0) return failure(76,__LINE__);
    editor.reset();
    if (tone(48000,440)<.39f) return failure(74,__LINE__);
    processor->releaseResources();
    std::cout << "Parallel delays, gain, stereo isolation, session restore and editor rendering passed.\n";
}


