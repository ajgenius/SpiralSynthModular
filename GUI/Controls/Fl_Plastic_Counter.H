#ifndef FL_PLASTIC_COUNTER_H
#define FL_PLASTIC_COUNTER_H

#include <FL/Fl.H>
#include <FL/Fl_Counter.H>
#include <FL/fl_draw.H>

class Fl_Plastic_Counter: public Fl_Counter
{
public:
	Fl_Plastic_Counter(int x,int y,int w,int h,const char *label=0): Fl_Counter(x,y,w,h,label) {
		box(FL_PLASTIC_UP_BOX);
		textsize(10);
	}
protected:
	typedef void (*ValueDrawer)(const char *, int, int, int, int);

	void draw() {
		draw_counter(NULL);
	}

	void draw_counter(ValueDrawer draw_value) {
		Fl_Counter::draw();
		const bool simple=type()==FL_SIMPLE_COUNTER;
		const int arrow=w()*(simple ? 20 : 15)/100;
		const int left=x()+(simple ? arrow : 2*arrow), width=w()-(simple ? 2 : 4)*arrow;
		draw_box(FL_THIN_DOWN_BOX,left,y(),width,h(),FL_BACKGROUND2_COLOR);
		char text[128];
		format(text);
		fl_font(textfont(),textsize());
		fl_color(active_r() ? textcolor() : fl_inactive(textcolor()));
		if (draw_value)
			draw_value(text, left, y(), width, h());
		else
			fl_draw(text,left,y(),width,h(),FL_ALIGN_CENTER);
		if (Fl::focus() == this)
			draw_focus(FL_THIN_DOWN_BOX, left, y(), width, h());
	}
};

#endif
