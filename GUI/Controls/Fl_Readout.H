#ifndef FL_READOUT_H
#define FL_READOUT_H

#include <FL/Fl.H>
#include <FL/Fl_Output.H>
#include <FL/fl_draw.H>

class Fl_Readout: public Fl_Output
{
public:
	Fl_Readout(int x,int y,int w,int h,const char *label=0): Fl_Output(x,y,w,h,label) {}
protected:
	void draw() {
		draw_box();
		fl_font(textfont(),textsize());
		fl_color(active_r() ? textcolor() : fl_inactive(textcolor()));
		fl_draw(value(),x()+6,y()+2,w()-12,h()-4,FL_ALIGN_RIGHT|FL_ALIGN_INSIDE|FL_ALIGN_CLIP);
	}
};

#endif
