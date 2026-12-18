#include <juce_audio_processors/juce_audio_processors.h>
#include <iostream>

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
            return 1;
        }
    }
    std::unique_ptr<juce::AudioProcessorEditor> editor(processor->createEditor());
    if (!editor || editor->createComponentSnapshot(editor->getLocalBounds()).isNull()) return 2;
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
    if (!snapshot("compact")) return 18;
    editor->setSize(1100,620);
    auto halo=[&](int x,int y) {
        return editor->createComponentSnapshot(editor->getLocalBounds()).getPixelAt(x,y);
    };
    auto idle=halo(179,175);
    clickGrid(179,200,0);
    if (halo(179,175)==idle || !snapshot("glow")) return 14;
    clickGrid(285,140,0);
    if (halo(179,175)!=idle) return 15;
    auto active=halo(285,114);
    clickGrid(285,140,2);
    if (halo(285,114)==active) return 16;
    clickGrid(285,140,2);
    if (halo(285,114)!=active) return 17;
    clickGrid(179,200);
    auto* header=dynamic_cast<juce::TextButton*>(editor->getComponentAt(95,133));
    auto* drive=dynamic_cast<juce::TextButton*>(editor->getComponentAt(95,165));
    if (!header || !drive || drive->getButtonText()!="DRIVE" || header->getToggleState()) return 37;
    header->setToggleState(true,juce::sendNotificationSync);
    auto* choice=dynamic_cast<juce::TextButton*>(editor->getComponentAt(95,165));
    if (!snapshot("drawer") || !choice || choice->getButtonText()!="NAM") return 9;
    header->setToggleState(false,juce::sendNotificationSync);
    if (choice->isVisible() || editor->getComponentAt(95,165)!=drive) return 38;
    header->setToggleState(true,juce::sendNotificationSync);
    choice->onClick();
    auto* close=dynamic_cast<juce::TextButton*>(editor->getComponentAt(1056,368));
    if (!close || !snapshot("amp")) return 10;
    close->onClick();
    if (close->isVisible()) return 11;
    clickGrid(179,200);
    if (!close->isVisible()) return 12;
    clickGrid(179,258);
    if (close->isVisible()) return 13;
    clickGrid(204,175);
    processor->getStateInformation(data);
    auto removed=juce::AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()));
    if (!removed || removed->getNumChildElements()!=4) return 39;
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
    if (!(unity>0)) return 24;
    editor.reset(processor->createEditor());
    editor->setVisible(true);
    clickGrid(179,200);
    auto* overlay=dynamic_cast<juce::Slider*>(editor->getComponentAt(160,182));
    auto* level=dynamic_cast<juce::Slider*>(editor->getComponentAt(530,480));
    if (!overlay || !level) return 25;
    auto* hp=dynamic_cast<juce::Slider*>(editor->getComponentAt(670,480));
    auto* lp=dynamic_cast<juce::Slider*>(editor->getComponentAt(810,480));
    if (!hp || !lp || hp->getValue()!=0 || lp->getValue()!=20000) return 34;
    overlay->setValue(-6,juce::sendNotificationSync);
    if (level->getValue()!=-6 || std::abs(irPeak()/unity-juce::Decibels::decibelsToGain(-6.f))>.001f) return 26;
    level->setValue(-60,juce::sendNotificationSync);
    if (overlay->getValue()!=-60 || irPeak()!=0) return 27;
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
    if (!(toneLevel(100)<bass*.03f && toneLevel(10000)<treble*.06f && toneLevel(1500)>bass*.5f)) return 35;
    processor->getStateInformation(data);
    auto filtered=juce::AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()));
    auto* cab=filtered->getChildElement(1);
    if (cab->getIntAttribute("highPass")!=1000 || cab->getIntAttribute("lowPass")!=2000) return 36;
    hp->setValue(0,juce::sendNotificationSync);
    lp->setValue(20000,juce::sendNotificationSync);
    clickGrid(126,200);
    clickGrid(338,200);
    clickGrid(179,140);
    if (!snapshot("fork")) return 28;
    processor->getStateInformation(data);
    auto forks=juce::AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()));
    if (forks->getStringAttribute("layout")!="fsfs") return 29;
    editor.reset();
    processor->setStateInformation(data.getData(),int(data.getSize()));
    buffer.clear();
    buffer.setSample(0,0,1);
    processor->processBlock(buffer,midi);
    if (std::abs(buffer.getSample(0,0)-.5f)>.001f || std::abs(buffer.getSample(0,8)-unity*.5f)>.001f) return 30;
    float reference=0;
    for (int power=0;power<=3;++power) {
        state.setAttribute("stages",power);
        juce::AudioProcessor::copyXmlToBinary(state,data);
        processor->setStateInformation(data.getData(),int(data.getSize()));
        float rms=toneLevel(1500);
        if (!power) reference=rms;
        if (!(reference>0 && std::abs(rms/reference-1)<.01f)) {
            std::cerr << "Cabinet RMS at " << (1<<power) << "x: " << rms << " vs " << reference << std::endl;
            return 40;
        }
    }
    state.setAttribute("stages",0);
    state.setAttribute("layout","fsss");
    insert(2,11,-6);
    state.getChildElement(1)->setAttribute("file",impulse.getFile().getFullPathName());
    juce::AudioProcessor::copyXmlToBinary(state,data);
    processor->setStateInformation(data.getData(),int(data.getSize()));
    if (std::abs(irPeak()/unity-.5f*(1+juce::Decibels::decibelsToGain(-6.f)))>.001f) return 31;
    editor.reset(processor->createEditor());
    editor->setVisible(true);
    clickGrid(179,260);
    if (!snapshot("blend")) return 32;
    clickGrid(126,200);
    processor->getStateInformation(data);
    auto serial=juce::AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()));
    if (serial->getStringAttribute("layout")!="sssss" || serial->getNumChildElements()!=4
        || serial->getChildElement(2)->getIntAttribute("slot")!=3) return 33;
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
            || (kind==18 && node->getDoubleAttribute("band5")!=6)) return 3;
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
                    if (!std::isfinite(buffer.getSample(c,i))) return 4;
                difference+=std::abs(buffer.getSample(0,i)-dry.getSample(0,i));
            }
        }
        if (difference<.01) {
            std::cerr << "Unchanged audio for block " << kind << std::endl;
            return 5;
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
                return 6;
            }
        }
    }
    state.deleteAllChildElements();
    // The last capture is A2. Switch its actual editor control and restore Lite.
    processor->prepareToPlay(48000,1024);
    editor.reset(processor->createEditor());
    editor->setVisible(true);
    clickGrid(179,200);
    auto* component=editor->getComponentAt(292,522);
    auto* selector=dynamic_cast<juce::ComboBox*>(component);
    if (!selector && component) selector=component->findParentComponentOfClass<juce::ComboBox>();
    if (!selector || selector->getText()!="Full") return 19;
    auto renderCapture=[&] {
        juce::AudioBuffer<float> audio(2,1024);
        audio.clear();
        for (int i=0;i<1024;++i) audio.setSample(0,i,.1f*std::sin(.1f*i));
        processor->processBlock(audio,midi);
        return audio;
    };
    auto full=renderCapture();
    selector->setSelectedId(1,juce::sendNotificationSync);
    auto lite=renderCapture();
    editor->setSize(1375,775);
    if (!snapshot("a2")) return 20;
    editor.reset();
    processor->getStateInformation(data);
    auto preset=juce::AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()));
    if (!preset || !preset->getChildElement(1)->getBoolAttribute("lite")) return 21;
    processor->setStateInformation(data.getData(),int(data.getSize()));
    auto restored=renderCapture();
    float difference=0;
    for (int i=0;i<1024;++i) {
        difference+=std::abs(full.getSample(0,i)-lite.getSample(0,i));
        if (!(std::abs(restored.getSample(0,i)-lite.getSample(0,i))<1.e-5f)) return 22;
    }
    if (!(difference>.001f && lite.getMagnitude(0,0,1024)>0)) return 23;
    state.setAttribute("mono",1);
    for (int power=0;power<=3;++power) {
        state.setAttribute("stages",power);
        juce::AudioProcessor::copyXmlToBinary(state,data);
        processor->setStateInformation(data.getData(),int(data.getSize()));
        processor->getStateInformation(data);
        auto saved=juce::AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()));
        if (!saved || !saved->getBoolAttribute("mono") || saved->getIntAttribute("stages",-1)!=power
            || (processor->getLatencySamples()>0)!=(power>0)) return 7;
        buffer.clear();
        for (int i=0;i<1024;++i) buffer.setSample(1,i,.5f);
        processor->processBlock(buffer,midi);
        for (int i=900;i<1024;++i)
            for (int c=0;c<2;++c)
                if (!(std::abs(buffer.getSample(c,i)-.25f)<.001f)) return 8;
    }
    processor->releaseResources();
    std::cout << "Parallel delays, gain, stereo isolation, session restore and editor rendering passed.\n";
}


