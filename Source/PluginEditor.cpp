#include "PluginEditor.h"
namespace {
const juce::Colour olive(0xff596044), dark(0xff25291f), cream(0xffeadbb7), brass(0xffb58b4e), amber(0xffd99a43);
const juce::String ids[]={"attack","hold","decay","release","maxAttenuation","selectivity"};
const juce::String captions[]={"ATTACK","HOLD","DECAY","RELEASE","MAX ATTENUATION","SELECTIVITY"};
const double mins[]={1,0,1,1,6,0}, maxs[]={500,1500,1500,3000,80,40};
}
void AutoAiutoLevelMeter::paint(juce::Graphics& g){
 auto b=getLocalBounds().toFloat(); g.setColour(dark);g.fillRoundedRectangle(b,6);
 auto face=b.reduced(5);g.setColour(juce::Colour(0xffe9d9b4));g.fillRoundedRectangle(face,4);
 auto c=juce::Point<float>(face.getCentreX(),face.getBottom()-12);float r=juce::jmin(face.getWidth()*.43f,face.getHeight()*.70f);
 for(int i=0;i<=10;++i){float p=i/10.0f,a=juce::MathConstants<float>::pi*(1.18f+p*.64f);float ri=r*(i%2?.84f:.77f),ro=r*.96f;
  g.setColour(juce::Colour(0xff554733));g.drawLine(c.x+std::cos(a)*ri,c.y+std::sin(a)*ri,c.x+std::cos(a)*ro,c.y+std::sin(a)*ro,i%2?0.7f:1.2f);}
 float db=level>1e-6f?juce::Decibels::gainToDecibels(level):-60;float p=juce::jlimit(0.0f,1.0f,(db+36)/36);
 float a=juce::MathConstants<float>::pi*(1.18f+p*.64f);juce::Point<float> tip(c.x+std::cos(a)*r*.82f,c.y+std::sin(a)*r*.82f);
 g.setColour(juce::Colour(0xff9b3429));g.drawLine(c.x,c.y,tip.x,tip.y,2);g.setColour(dark);g.fillEllipse(juce::Rectangle<float>(7,7).withCentre(c));
 g.setColour(juce::Colour(0xff6d5838));g.setFont(juce::Font(8,juce::Font::bold));g.drawText("VU",face.removeFromBottom(13),juce::Justification::centred);
}
AutoAiutoAudioProcessorEditor::AutoAiutoAudioProcessorEditor(AutoAiutoAudioProcessor& p):AudioProcessorEditor(&p),processor(p){
 setLookAndFeel(&look);look.setColour(juce::Slider::textBoxTextColourId,cream);look.setColour(juce::Slider::textBoxBackgroundColourId,dark);
 look.setColour(juce::Slider::textBoxOutlineColourId,brass);look.setColour(juce::Label::textColourId,cream);
 look.setColour(juce::ToggleButton::textColourId,cream);
 for(int i=0;i<6;++i){
  labels[i].setText(captions[i],juce::dontSendNotification);labels[i].setJustificationType(juce::Justification::centred);labels[i].setFont(juce::Font(10,juce::Font::bold));addAndMakeVisible(labels[i]);
  auto& s=knobs[i];s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);s.setTextBoxStyle(juce::Slider::TextBoxBelow,false,66,18);s.setRange(mins[i],maxs[i]);
  s.setValue(processor.parameters.getRawParameterValue(ids[i])->load());s.setNumDecimalPlacesToDisplay(i>=4?1:0);s.setTextValueSuffix(i>=4?" dB":" ms");addAndMakeVisible(s);
  s.onValueChange=[this,i]{if(auto* q=processor.parameters.getParameter(ids[i]))q->setValueNotifyingHost(q->convertTo0to1((float)knobs[i].getValue()));};
 }
 automation.setButtonText("SEND AUTOMATION");automation.setClickingTogglesState(true);
 automation.setToggleState(processor.parameters.getRawParameterValue("enabled")->load()>.5f,juce::dontSendNotification);
 automation.onClick=[this]{if(auto*q=processor.parameters.getParameter("enabled"))q->setValueNotifyingHost(automation.getToggleState()?1.0f:0.0f);};addAndMakeVisible(automation);
 for(int i=0;i<8;++i){channelLabels[i].setText("MIC "+juce::String(i+1),juce::dontSendNotification);channelLabels[i].setJustificationType(juce::Justification::centred);channelLabels[i].setFont(juce::Font(11,juce::Font::bold));addAndMakeVisible(channelLabels[i]);addAndMakeVisible(meters[i]);}
 setSize(1120,620);startTimerHz(15);
}
AutoAiutoAudioProcessorEditor::~AutoAiutoAudioProcessorEditor(){setLookAndFeel(nullptr);}
void AutoAiutoAudioProcessorEditor::paint(juce::Graphics& g){
 auto b=getLocalBounds().toFloat();g.fillAll(dark);g.setColour(olive);g.fillRoundedRectangle(b.reduced(7),12);
 juce::Random rng(0xA170A170);for(int i=0;i<2800;++i){float x=10+rng.nextFloat()*(getWidth()-20),y=10+rng.nextFloat()*(getHeight()-20),r=.3f+rng.nextFloat();g.setColour((rng.nextBool()?cream:dark).withAlpha(.10f+rng.nextFloat()*.12f));g.fillEllipse(x,y,r,r);}
 g.setColour(brass.withAlpha(.8f));g.drawRoundedRectangle(b.reduced(7),12,2);g.setColour(cream);g.setFont(juce::Font(29,juce::Font::bold));g.drawText("AUTO AIUTO",42,20,400,40,juce::Justification::left);
 g.setColour(cream.withAlpha(.75f));g.setFont(juce::Font(11,juce::Font::bold));g.drawText("8-CHANNEL DOMINANCE AUTOMATION",44,59,420,18,juce::Justification::left);g.drawText("FABIO PERTILE",getWidth()-230,34,170,20,juce::Justification::right);
 g.setColour(brass);g.drawRoundedRectangle(juce::Rectangle<float>(25,95,820,495),8,1.4f);g.drawRoundedRectangle(juce::Rectangle<float>(860,95,235,495),8,1.4f);
 g.setColour(cream.withAlpha(.8f));g.setFont(juce::Font(10,juce::Font::bold));g.drawText("MICROPHONE CHANNELS",42,102,300,18,juce::Justification::left);g.drawText("FADER BALLISTICS & DOMINANCE",875,102,210,18,juce::Justification::centred);
}
void AutoAiutoAudioProcessorEditor::resized(){
 for(int i=0;i<8;++i){int x=39+i*100;channelLabels[i].setBounds(x,142,88,22);meters[i].setBounds(x+6,176,76,230);}
 const int x[]={878,986,878,986,878,986},y[]={140,140,280,280,420,420};
 for(int i=0;i<6;++i){labels[i].setBounds(x[i]-4,y[i]-20,100,18);knobs[i].setBounds(x[i],y[i],92,100);}
 automation.setBounds(895,550,165,28);
}
void AutoAiutoAudioProcessorEditor::timerCallback(){auto a=processor.getActivity();for(int i=0;i<8;++i)meters[i].setLevel(a[i]);}
