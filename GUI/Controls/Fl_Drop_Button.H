#ifndef FL_DROP_BUTTON_H
#define FL_DROP_BUTTON_H

#include <FL/Fl.H>
#include <FL/Fl_Button.H>
#include <FL/fl_draw.H>
#include <string>

class Fl_Drop_Button: public Fl_Button
{
public:
	Fl_Drop_Button(int x,int y,int w,int h,const char *label=0): Fl_Button(x,y,w,h,label) {
		box(FL_PLASTIC_UP_BOX);
		labelsize(10);
	}
protected:
	void draw() {
		draw_box(value() ? fl_down(box()) : box(),color());
		fl_font(labelfont(),labelsize());
		fl_color(active_r() ? labelcolor() : fl_inactive(labelcolor()));
		const int room=w()-22;
		std::string text(label() ? label() : "");

		if (fl_width(text.c_str()) > room)
		{
			const std::string ellipsis="\xe2\x80\xa6";
			while (!text.empty() && fl_width((text + ellipsis).c_str()) > room)
			{
				size_t end=text.size()-1;
				while (end && (static_cast<unsigned char>(text[end]) & 0xc0) == 0x80)
					--end;
				text.erase(end);
			}

			text+=ellipsis;
		}

		fl_push_clip(x()+3,y(),room,h());
		fl_draw(text.c_str(),x()+3,y()+(h()+fl_height())/2-fl_descent());
		fl_pop_clip();

		const int left=x()+w()-14, top=y()+h()/2-2;
		fl_line(left,top,left+3,top+3,left+6,top);
		fl_line(left+1,top,left+3,top+2,left+5,top);
		if (Fl::focus() == this)
			draw_focus();
	}
};

#endif
