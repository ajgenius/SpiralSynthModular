// SPDX-License-Identifier: GPL-2.0-or-later
#include "Controls.h"
#include "ClassicHorizontalScroll.h"
#include "Input/IntegerSpinner.h"
#include "FltkSupport.h"
#include "FltkTheme.h"
#include "Fl_Knob.H"
#include "Fl_LED_Button.H"
#include "Fl_Plastic_Counter.H"
#include "Fl_VirtualScrollArea.H"
#include "JSON.h"
#include "PanelProperty.h"
#include "WS_InvSine.h"
#include "WS_Noise.h"
#include "WS_Pulse1.h"
#include "WS_Pulse2.h"
#include "WS_RevSaw.h"
#include "WS_Saw.h"
#include "WS_Sine.h"
#include "WS_Square.h"
#include "WS_Tri.h"
#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Color_Chooser.H>
#include <FL/Fl_Counter.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_File_Chooser.H>
#include <FL/Fl_Hold_Browser.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Pixmap.H>
#include <FL/Fl_Repeat_Button.H>
#include <FL/Fl_Slider.H>
#include <FL/Fl_Tabs.H>
#include <FL/Fl_Valuator.H>
#include <FL/fl_ask.H>
#include <FL/fl_draw.H>
#include <algorithm>
#include <cmath>
#include "../../../SharedPointer.h"
#include <vector>

namespace Spiral
{
	namespace Panels
	{
		namespace
		{
			class FltkValue: public FltkView, public virtual ValueView
			{
			public:
				explicit FltkValue(Fl_Valuator *valuator): FltkView(valuator), m_Valuator(valuator) {}

				void SetRange(double low, double high)
				{
					m_Valuator->range(low, high);
				}

				double Low() const
				{
					return m_Valuator->minimum();
				}

				double High() const
				{
					return m_Valuator->maximum();
				}

				void SetStep(double step)
				{
					m_Valuator->step(step);
				}

				void SetValue(double value)
				{
					m_Valuator->value(value);
				}

			protected:
				Fl_Valuator *m_Valuator;
			};

			class FltkSlider: public FltkValue, public virtual SliderView
			{
			public:
				explicit FltkSlider(Fl_Slider *slider): FltkValue(slider) {}

				void SetValueLabel(const std::string &text, bool left)
				{
					m_Valuator->align(FL_ALIGN_INSIDE | (left ? FL_ALIGN_LEFT : FL_ALIGN_RIGHT));
					m_Valuator->copy_label(text.c_str());
				}
			};

			class FltkCheck: public FltkView, public virtual CheckView
			{
			public:
				FltkCheck(Fl_Button *button, Fl_Pixmap *glyph = NULL)
					: FltkView(button), m_Button(button), m_Glyph(glyph)
				{
				}

				~FltkCheck()
				{
					delete m_Glyph;
				}

				void SetChecked(bool checked)
				{
					if (Fl::pushed() != m_Button)
						m_Button->value(checked);
				}

			private:
				Fl_Button *m_Button;
				Fl_Pixmap *m_Glyph;
			};

			class FltkSpinner: public FltkValue, public virtual SpinnerView
			{
			public:
				explicit FltkSpinner(Fl_Counter *counter): FltkValue(counter), m_Counter(counter) {}

				void SetSteps(double step, double page)
				{
					m_Counter->step(step, page);
				}

			private:
				Fl_Counter *m_Counter;
			};

			class FltkIntegerSpinner: public FltkView, public virtual SpinnerView
			{
			public:
				FltkIntegerSpinner(IntegerSpinner *spinner, SpinnerControl &control):
					FltkView(spinner), m_Spinner(spinner)
				{
					spinner->callback(Changed, &control);
				}

				void SetRange(double low, double high)
				{
					m_Spinner->Minimum = (int)low;
					m_Spinner->Maximum = (int)high;
				}

				double Low() const
				{
					return m_Spinner->Minimum;
				}

				double High() const
				{
					return m_Spinner->Maximum;
				}

				void SetStep(double step)
				{
					m_Spinner->Step = std::max(1, (int)step);
				}

				void SetSteps(double step, double page)
				{
					SetStep(step);
					m_Spinner->Page = std::max(1, (int)page);
				}

				void SetValue(double value)
				{
					m_Spinner->SetValue(value);
				}

				bool Drivable() const { return true; }
				bool Drive(double amount, bool &)
				{
					m_Spinner->Change(Low() + amount * (High() - Low()));
					return true;
				}

			private:
				IntegerSpinner *m_Spinner;
				static void Changed(Fl_Widget *widget, void *data)
				{
					static_cast<SpinnerControl *>(data)->Changed(static_cast<IntegerSpinner *>(widget)->Value());
				}
			};

			class FltkText: public FltkView, public virtual TextView
			{
			public:
				explicit FltkText(Fl_Input *input): FltkView(input), m_Input(input) {}

				void SetText(const std::string &text)
				{
					m_Input->value(text.c_str());
				}

				std::string Text() const
				{
					return m_Input->value();
				}

			private:
				Fl_Input *m_Input;
			};

			void DrawDivision(const Fl_Label *label, int x, int y, int, int height, Fl_Align)
			{
				const std::string text(label->value);
				const int mid = y + height / 2;
				const int flags = text == "1/16" ? 2 : text == "1/8" ? 1 : 0;

				fl_color(label->color);
				if (text != "None")
				{
					if (text == "1/2" || text == "3/4")
						fl_arc(x, mid + 1, 8, 6, 0, 360);
					else
						fl_pie(x, mid + 1, 8, 6, 0, 360);
					fl_rectf(x + 7, mid - 7, 1, 11);
					if (text == "3/4" || text == "3/8")
						fl_pie(x + 10, mid + 2, 3, 3, 0, 360);
					for (int i = 0; i < flags; ++i)
					{
						const int top = mid - 7 + i * 4;
						fl_begin_line();
						fl_curve(x + 7, top, x + 8, top + 3, x + 13, top + 2, x + 12, top + 8);
						fl_end_line();
					}
				}

				fl_font(label->font, label->size);
				fl_draw(label->value, x + 19, mid + (fl_height() - fl_descent() * 2) / 2);
			}

			void MeasureDivision(const Fl_Label *, int &width, int &height)
			{
				width = 54;
				height = 17;
			}

			class FltkChoice: public FltkView, public virtual DynamicChoiceView
			{
			public:
				FltkChoice(Fl_Choice *choice, bool gear, bool rhythm):
					FltkView(choice), m_Choice(choice), m_Gear(gear), m_Rhythm(rhythm), m_Checked(-1)
				{
					if (rhythm)
						Fl::set_labeltype(FL_FREE_LABELTYPE, DrawDivision, MeasureDivision);
				}

				int AddItem(const std::string &text, bool literal)
				{
					if (!literal && !m_Rhythm)
						return m_Choice->add(text.c_str());

					const int index = m_Choice->add("x", 0, NULL, NULL, m_Gear ? FL_MENU_RADIO : 0);
					m_Choice->replace(index, text.c_str());
					if (m_Rhythm)
						const_cast<Fl_Menu_Item *>(m_Choice->menu())[index].labeltype(FL_FREE_LABELTYPE);

					return index;
				}

				void Select(int index)
				{
					if (!m_Choice->menu() || index >= m_Choice->size() - 1)
						return;

					if (index < 0)
						m_Choice->value(static_cast<const Fl_Menu_Item *>(NULL));
					else
						m_Choice->value(index);
					if (m_Gear && m_Checked != index)
					{
						if (m_Checked >= 0)
							m_Choice->mode(m_Checked, m_Choice->mode(m_Checked) & ~FL_MENU_VALUE);
						if (index >= 0)
							m_Choice->mode(index, m_Choice->mode(index) | FL_MENU_VALUE);
						m_Checked = index;
					}
				}

				void SetItems(const Spiral::Data::ControlValue::Rows &rows);

			private:
				Fl_Choice *m_Choice;
				bool m_Gear, m_Rhythm;
				int m_Checked;
			};

			class FltkTabs: public FltkView, public virtual ContainerView
			{
			public:
				FltkTabs(Fl_Tabs *tabs, const FltkLook &pageLook):
					FltkView(tabs),
					m_Tabs(tabs),
					m_Page(NULL),
					m_Pages(0),
					m_PageLook(pageLook)
				{
				}

				void BeginPage(const std::string &title, int x, int y, int w, int h)
				{
					m_Page = new Fl_Group(x, y, w, h);
					m_Page->copy_label(title.c_str());
					m_PageLook.Apply(m_Page);
				}

				void EndPage()
				{
					m_Page->end();

					if (m_Pages++ > 0)
						m_Page->hide();
				}

				void End(int, int, bool, int, int)
				{
					m_Tabs->end();
				}

			private:
				Fl_Tabs *m_Tabs;
				Fl_Group *m_Page;
				int m_Pages;
				FltkLook m_PageLook;
			};

			class FltkScrollArea: public FltkView, public virtual ContainerView
			{
			public:
				explicit FltkScrollArea(Fl_VirtualScrollArea *area): FltkView(area), m_Area(area) {}

				void BeginPage(const std::string &, int, int, int, int) {}
				void EndPage() {}

				void End(int contentW, int contentH, bool hasView, int viewX, int viewY)
				{
					m_Area->end();
					m_Area->SetContentSize(contentW, contentH);

					if (hasView)
						m_Area->SetView(viewX, viewY);
				}

			private:
				Fl_VirtualScrollArea *m_Area;
			};

			class FltkDialogs: public Dialogs
			{
			public:
				FltkDialogs()
				{
					Dialogs::Set(this);
				}

				int ChooseFrom(const std::vector<std::string> &options)
				{
					Fl_Double_Window *window = new Fl_Double_Window(300, 300);
					const FltkLook look = FltkTheme::Base("Dialog");
					Fl_Button *ok = new Fl_Button(10, 275, 40, 20, "Ok");
					look.Apply(ok);
					Fl_Button *cancel = new Fl_Button(50, 275, 40, 20, "Cancel");
					look.Apply(cancel);
					Fl_Hold_Browser *browser = new Fl_Hold_Browser(5, 5, 290, 265, "");

					for (size_t i = 0; i < options.size(); ++i)
						browser->add(options[i].c_str());

					window->end();
					window->set_modal();
					window->show();
					int choice = -1;

					for (;;)
					{
						Fl::wait();
						Fl_Widget *o = Fl::readqueue();

						if (o == ok || o == browser)
						{
							choice = browser->value() - 1;

							break;
						}

						if (o == cancel || o == window || !window->shown())
							break;
					}

					window->hide();
					delete window;

					return choice;
				}

				int ChooseFromAt(const std::vector<std::string> &options, ControlView &anchor)
				{
					FltkView *view = dynamic_cast<FltkView *>(&anchor);
					if (!view)
						return ChooseFrom(options);

					Fl_Widget *row = view->Widget();
					if (!row->window() || options.empty())
						return -1;

					row->window()->make_current();
					std::vector<Fl_Menu_Item> menu(options.size() + 1);
					std::vector<std::string> labels(options);

					for (size_t i = 0; i < labels.size(); ++i)
					{
						for (size_t at = 0; (at = labels[i].find('&', at)) != std::string::npos; at += 2)
							labels[i].insert(at, 1, '&');
						menu[i].label(labels[i].c_str());
					}

					const Fl_Menu_Item *item = menu[0].pulldown(row->x(), row->y(), row->w(), row->h());
					return item ? int(item - &menu[0]) : -1;
				}

				void ChooseFile(bool, const std::string &title, const std::string &filter, Completed done,
					void *request)
				{
					done(request, fl_file_chooser(title.c_str(), filter.empty() ? NULL : filter.c_str(), NULL));
				}

				Spiral::Data::Handlers::Answer Ask(const std::string &question, const std::string &warning)
				{
					if (question.empty())
						return fl_choice("%s", "Cancel", "OK", NULL, warning.c_str())
							? Spiral::Data::Handlers::Yes : Spiral::Data::Handlers::Cancel;

					switch (fl_choice("%s%s%s", "Cancel", "No", "Yes", question.c_str(),
						warning.empty() ? "" : "\n\n", warning.c_str()))
					{
						case 1: return Spiral::Data::Handlers::No;
						case 2: return Spiral::Data::Handlers::Yes;
					}

					return Spiral::Data::Handlers::Cancel;
				}
			};

			FltkDialogs s_Dialogs;

			void DrawCentredValue(const char *text, int x, int y, int w, int h)
			{
				if (!text || !*text || w < 4 || h < 4)
					return;

				const Fl_Font font = fl_font();
				const Fl_Fontsize size = fl_size();
				int dx, dy, width, height;
				fl_text_extents(text, dx, dy, width, height);
				for (int smaller = size - 1; width > w - 4 && smaller >= 7; --smaller)
				{
					fl_font(font, smaller);
					fl_text_extents(text, dx, dy, width, height);
				}

				const int left = x + std::max(2, (w - width + 1) / 2) - dx;
				fl_push_clip(x + 1, y + 1, w - 2, h - 2);
				fl_draw(text, left, y + (h - height) / 2 - dy);
				fl_pop_clip();
				fl_font(font, size);
			}

			class CentredInput: public Fl_Input
			{
			public:
				CentredInput(int x, int y, int w, int h) : Fl_Input(x, y, w, h) {}

				void draw()
				{
					if (Fl::focus() == this)
					{
						Fl_Input::draw();
						return;
					}

					draw_box();
					fl_font(textfont(), textsize());
					fl_color(active_r() ? textcolor() : fl_inactive(textcolor()));
					DrawCentredValue(value(), x(), y(), w(), h());
				}
			};

			class Counter: public Fl_Plastic_Counter
			{
			public:
				Counter(int x, int y, int w, int h):
				    Fl_Plastic_Counter(x, y, w, h), Recessed(true), Centred(false) {}

				bool Recessed;
				bool Centred;

				int handle(int event)
				{
					if (event == FL_PUSH)
						Fl::focus(this);

					return Fl_Plastic_Counter::handle(event);
				}

			protected:
				void draw()
				{
					if (Recessed)
						draw_counter(Centred ? DrawCentredValue : NULL);
					else
						Fl_Counter::draw();
				}
			};

			class LabelBox: public Fl_Box
			{
			public:
				LabelBox(int x, int y, int w, int h): Fl_Box(x, y, w, h) {}

				void draw()
				{
					int width = 0, height = 0;
					measure_label(width, height);
					const Fl_Align centred = align();

					if (height > h())
						align((centred & ~(FL_ALIGN_TOP | FL_ALIGN_BOTTOM)) | FL_ALIGN_TOP);
					Fl_Box::draw();
					align(centred);
				}
			};

			class FltkLabel: public FltkView, public virtual LabelView
			{
			public:
				explicit FltkLabel(Fl_Box *box): FltkView(box), m_Box(box) {}

				void SetText(const std::string &text)
				{
					m_Box->copy_label(text.c_str());
				}

			private:
				Fl_Box *m_Box;
			};

			class FltkColorPicker: public FltkView, public virtual ColorView
			{
			public:
				FltkColorPicker(Fl_Button *button): FltkView(button), m_Button(button) {}

				void SetRGB(int rgb)
				{
					const Fl_Color color = rgb < 0 ? FL_FOREGROUND_COLOR : fl_rgb_color(rgb >> 16, rgb >> 8, rgb);
					if (m_Button->color() != color)
					{
						m_Button->color(color);
						m_Button->redraw();
					}
				}

			private:
				Fl_Button *m_Button;
			};

			void ChooseColor(Fl_Widget *widget, void *data)
			{
				unsigned char r, g, b;
				Fl::get_color(widget->color(), r, g, b);
				Fl_Widget_Tracker tracker(widget);

				if (fl_color_chooser("Choose color", r, g, b) && !tracker.deleted())
					static_cast<ColorPickerControl *>(data)->Changed((r << 16) | (g << 8) | b);
			}

			ControlView *MakeColorPicker(PanelControl &control, const Spumoni::JSON &)
			{
				Fl_Button *button = new Fl_Button(control.X(), control.Y(), control.W(), control.H());
				button->box(FL_BORDER_BOX);
				button->callback(ChooseColor, static_cast<ColorPickerControl *>(&control));
				return new FltkColorPicker(button);
			}

			void KnobChanged(Fl_Widget *widget, void *data)
			{
				static_cast<KnobControl *>(data)->Changed(static_cast<Fl_Valuator *>(widget)->value());
			}

			ControlView *MakeKnob(PanelControl &control, const Spumoni::JSON &node)
			{
				Fl_Knob *knob = new Fl_Knob(control.X(), control.Y(), control.W(), control.H());
				const FltkLook look = FltkTheme::For(control, "Knob", node);
				look.Apply(knob);
				knob->type(look.Text("knob_type") == "dot" ? Fl_Knob::DOTLIN : Fl_Knob::LINELIN);
				knob->scaleticks((int)Number(node, "scale_ticks", 10));
				if (node.Get("cursor"))
					knob->cursor((int)Number(node, "cursor", 30));
				knob->callback(KnobChanged, static_cast<KnobControl *>(&control));

				return new FltkValue(knob);
			}

			void SliderChanged(Fl_Widget *widget, void *data)
			{
				static_cast<SliderControl *>(data)->Changed(static_cast<Fl_Valuator *>(widget)->value());
			}

			ControlView *MakeSlider(PanelControl &control, const Spumoni::JSON &node)
			{
				SliderControl &slider = static_cast<SliderControl &>(control);
				Fl_Slider *widget = new Fl_Slider(control.X(), control.Y(), control.W(), control.H());
				const FltkLook look =
					FltkTheme::For(control, "Slider", node, slider.HasValueLabel() ? "value_label" : "");

				if (look.Text("slider_type") == "plain")
					widget->type(slider.Vertical() ? FL_VERTICAL : FL_HORIZONTAL);
				else
					widget->type(slider.Vertical() ? FL_VERT_NICE_SLIDER : FL_HOR_NICE_SLIDER);

				look.Apply(widget);

				widget->callback(SliderChanged, &slider);

				return new FltkSlider(widget);
			}

			void CheckChanged(Fl_Widget *widget, void *data)
			{
				static_cast<CheckBoxControl *>(data)->Changed(static_cast<Fl_Button *>(widget)->value() != 0);
			}

			ControlView *MakeCheckBox(PanelControl &control, const Spumoni::JSON &node)
			{
				Fl_Check_Button *button = new Fl_Check_Button(control.X(), control.Y(), control.W(), control.H());
				button->copy_label(Text(node, "text").c_str());
				FltkTheme::For(control, "CheckBox", node, "", FltkTheme::SizeLabel).Apply(button);
				button->callback(CheckChanged, static_cast<CheckBoxControl *>(&control));

				return new FltkCheck(button);
			}

			ControlView *MakeEtchedFrame(PanelControl &control, const Spumoni::JSON &)
			{
				Fl_Box *frame = new Fl_Box(control.X(), control.Y(), control.W(), control.H());
				frame->box(FL_ENGRAVED_FRAME);
				return new FltkView(frame);
			}

			ControlView *MakeLabel(PanelControl &control, const Spumoni::JSON &node)
			{
				Fl_Box *box = new LabelBox(control.X(), control.Y(), control.W(), control.H());
				box->copy_label(Text(node, "text").c_str());
				FltkTheme::For(control, "Label", node, static_cast<LabelControl &>(control).Indexed() ? "indexed" : "",
					FltkTheme::SizeLabel)
					.Apply(box);
				const std::string align = Text(node, "align");
				const bool clip = node.Get("clip") && node.Get("clip")->AsBool();
				box->align(FL_ALIGN_INSIDE | (clip ? FL_ALIGN_CLIP : 0) |
					(align == "left" ? FL_ALIGN_LEFT : align == "right" ? FL_ALIGN_RIGHT : FL_ALIGN_CENTER));

				return new FltkLabel(box);
			}

			Fl_Pixmap *MakeGlyph(const Spumoni::JSON &node)
			{
				static const struct
				{
					const char *name;
					unsigned char **image;
				} glyphs[] = {{"sine", image_Sine}, {"triangle", image_Tri}, {"square", image_Square},
					{"saw", image_Saw},
					{"reverse_saw", image_RevSaw}, {"pulse1", image_Pulse1}, {"pulse2", image_Pulse2},
					{"inverse_sine", image_InvSine}, {"noise", image_Noise}};
				const std::string glyph = Text(node, "glyph");

				for (size_t i = 0; i < sizeof glyphs / sizeof glyphs[0]; ++i)
				{
					if (glyph == glyphs[i].name)
						return new Fl_Pixmap(glyphs[i].image);
				}

				return NULL;
			}

			ControlView *MakeRadioButton(PanelControl &control, const Spumoni::JSON &node)
			{
				Fl_LED_Button *button = new Fl_LED_Button(control.X(), control.Y(), control.W(), control.H());
				button->type(FL_RADIO_BUTTON);
				Fl_Pixmap *pixmap = MakeGlyph(node);
				const FltkLook look = FltkTheme::For(control, "RadioButton", node, pixmap ? "glyph" : "text");
				look.Apply(button);

				if (look.Has("down_box"))
					button->down_box(look.Box("down_box"));

				if (pixmap)
					pixmap->label(button);
				else
				{
					button->copy_label(Text(node, "text").c_str());
					button->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
				}

				button->callback(CheckChanged, static_cast<CheckBoxControl *>(&control));

				return new FltkCheck(button, pixmap);
			}

			void SpinnerChanged(Fl_Widget *widget, void *data)
			{
				static_cast<SpinnerControl *>(data)->Changed(static_cast<Fl_Valuator *>(widget)->value());
			}

			ControlView *MakeSpinner(PanelControl &control, const Spumoni::JSON &node)
			{
				if (node.Get("integer_entry") && node.Get("integer_entry")->AsBool())
				{
					const FltkLook look = FltkTheme::For(control, "Spinner", node, "", FltkTheme::SizeText);
					IntegerSpinner *spinner = new IntegerSpinner(control.X(), control.Y(), control.W(),
						control.H(), look.Size("text_size"));
					spinner->ButtonColor(look.Colour("color"));

					return new FltkIntegerSpinner(spinner, static_cast<SpinnerControl &>(control));
				}

				const Spumoni::JSON *simple = node.Get("simple");
				Counter *counter = new Counter(control.X(), control.Y(), control.W(), control.H());
				counter->type(!simple || simple->AsBool() ? FL_SIMPLE_COUNTER : FL_NORMAL_COUNTER);
				const FltkLook look = FltkTheme::For(control, "Spinner", node, "", FltkTheme::SizeText);
				look.Apply(counter);
				look.ApplyText(counter);
				counter->Recessed = look.Text("field") != "box";
				counter->Centred = look.Text("text_align") == "center";
				counter->callback(SpinnerChanged, static_cast<SpinnerControl *>(&control));

				return new FltkSpinner(counter);
			}

			void TextChanged(Fl_Widget *widget, void *data)
			{
				static_cast<TextEntryControl *>(data)->Changed(static_cast<Fl_Input *>(widget)->value());
			}

			ControlView *MakeTextEntry(PanelControl &control, const Spumoni::JSON &node)
			{
				const FltkLook look = FltkTheme::For(control, "TextEntry", node);
				Fl_Input *input = look.Text("text_align") == "center"
					? new CentredInput(control.X(), control.Y(), control.W(), control.H())
					: new Fl_Input(control.X(), control.Y(), control.W(), control.H());
				look.Apply(input);
				look.ApplyText(input);

				input->when(FL_WHEN_ENTER_KEY | FL_WHEN_RELEASE);
				input->callback(TextChanged, static_cast<TextEntryControl *>(&control));

				return new FltkText(input);
			}

			struct ChoiceItems
			{
				Spiral::Data::ControlValue::Rows Rows;
				std::vector<Fl_Menu_Item> Menu;

				ChoiceItems(const Spiral::Data::ControlValue::Rows &rows, bool gear, bool rhythm):
					Rows(rows), Menu(rows.size() + 1)
				{
					for (size_t i = 0; i < Rows.size(); ++i)
					{
						Menu[i].label(Rows[i].second.c_str());
						if (gear)
							Menu[i].flags = FL_MENU_RADIO;
						if (rhythm)
							Menu[i].labeltype(FL_FREE_LABELTYPE);
					}
				}
			};

			class MenuChoice: public Fl_Choice
			{
			public:
				MenuChoice(int x, int y, int w, int h): Fl_Choice(x, y, w, h) {}

				typedef SSMCompat::shared_ptr<ChoiceItems> Items;
				Items Bound;

				int handle(int event)
				{
					if (!Bound || !menu() || !menu()->text)
						return Fl_Choice::handle(event);

					const bool space = event == FL_KEYBOARD && Fl::event_key() == ' ' &&
					                   !Fl::event_state(FL_SHIFT | FL_CTRL | FL_ALT | FL_META);
					if (event != FL_PUSH && !space && !(event == FL_SHORTCUT && Fl_Widget::test_shortcut()))
						return Fl_Choice::handle(event);

					if (Fl::visible_focus())
						Fl::focus(this);
					FltkView::PopupChoice(*this, *this);
					return 1;
				}

				void draw()
				{
					draw_box();
					const Fl_Menu_Item *item = mvalue();
					fl_color(active_r() && (!item || item->active()) ? textcolor() : fl_inactive(textcolor()));
					fl_font(textfont(), textsize());

					if (item && item->label() && item->labeltype() == FL_FREE_LABELTYPE)
					{
						Fl_Label label = {};
						label.value = item->label();
						label.color = fl_color();
						label.font = textfont();
						label.size = textsize();
						DrawDivision(&label, x() + 5, y(), w() - 19, h(), FL_ALIGN_LEFT);
					}
					else if (item && item->label())
						fl_draw(item->label(), x() + 3, y(), w() - 19, h(),
							FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
					const int cx = x() + w() - 11, cy = y() + h() / 2;
					fl_polygon(cx - 4, cy - 2, cx + 4, cy - 2, cx, cy + 2);

					if (Fl::focus() == this && Fl::visible_focus())
						draw_focus();
				}
			};

			void FltkChoice::SetItems(const Spiral::Data::ControlValue::Rows &rows)
			{
				MenuChoice *choice = static_cast<MenuChoice *>(m_Choice);
				MenuChoice::Items items(new ChoiceItems(rows, m_Gear, m_Rhythm));
				choice->menu(rows.empty() ? NULL : &items->Menu[0]);
				choice->Bound = items;
				m_Checked = -1;
			}

			class GearChoice: public MenuChoice
			{
			public:
				GearChoice(int x, int y, int w, int h): MenuChoice(x, y, w, h) {}

				void draw()
				{
					draw_box();
					fl_color(active_r() ? labelcolor() : fl_inactive(labelcolor()));
					const int cx = x() + w() / 2, cy = y() + h() / 2;
					const int radius = std::max(1, (std::min(w(), h()) - 8) / 2);
					fl_line_style(FL_SOLID, 2);
					fl_circle(cx, cy, radius * .66);

					for (int tooth = 0; tooth < 8; ++tooth)
					{
						const double angle = tooth * 3.141592653589793 / 4;
						const double dx = radius * std::cos(angle), dy = radius * std::sin(angle);
						fl_line((int)std::floor(cx + dx * .65 + .5), (int)std::floor(cy + dy * .65 + .5),
							(int)std::floor(cx + dx + .5), (int)std::floor(cy + dy + .5));
					}

					fl_line_style(FL_SOLID);
					fl_circle(cx, cy, radius * .23);

					if (Fl::focus() == this && Fl::visible_focus())
						draw_focus();
				}
			};

			void ChoiceChanged(Fl_Widget *widget, void *data)
			{
				static_cast<ChoiceControl *>(data)->Changed(static_cast<Fl_Choice *>(widget)->value());
			}

			ControlView *MakeChoice(PanelControl &control, const Spumoni::JSON &node)
			{
				const bool gear = Text(node, "icon") == "gear";
				Fl_Choice *choice = gear ? new GearChoice(control.X(), control.Y(), control.W(), control.H())
					: new MenuChoice(control.X(), control.Y(), control.W(), control.H());
				const FltkLook look = FltkTheme::For(control, gear ? "Button" : "Choice", node, "",
					FltkTheme::SizeLabel | FltkTheme::SizeText);
				look.Apply(choice);
				look.ApplyText(choice);
				if (node.Get("items") && node.Get("items")->GetType() == Spumoni::JSON::Object)
					choice->when(choice->when() | FL_WHEN_NOT_CHANGED);

				choice->callback(ChoiceChanged, static_cast<ChoiceControl *>(&control));

				return new FltkChoice(choice, gear, Text(node, "icon") == "rhythm");
			}

			class ConnectionButton: public Fl_Button
			{
			public:
				ConnectionButton(int x, int y, int w, int h, const FltkLook &look): Fl_Button(x, y, w, h),
					m_InactiveInk(look.Colour("inactive_label_color")), m_InactiveFace(look.Colour("inactive_color")) {}

				void draw()
				{
					if (active_r())
					{
						Fl_Button::draw();
						return;
					}

					draw_box(FL_BORDER_BOX, m_InactiveFace);
					fl_font(labelfont(), labelsize());
					fl_color(m_InactiveInk);
					fl_draw(label(), x(), y(), w(), h(), FL_ALIGN_CENTER);
				}

			private:
				Fl_Color m_InactiveInk, m_InactiveFace;
			};

			ControlView *MakeButton(PanelControl &control, const Spumoni::JSON &node)
			{
				ButtonControl &owner = static_cast<ButtonControl &>(control);
				const Spumoni::JSON *repeat = node.Get("repeat");
				const bool repeats = repeat && (repeat->GetType() == Spumoni::JSON::Object ||
						(repeat->GetType() == Spumoni::JSON::Boolean && repeat->AsBool()));
				const FltkLook look = FltkTheme::For(control, "Button", node, "", FltkTheme::SizeLabel);
				Fl_Button *button;

				if (repeats)
					button = new Fl_Repeat_Button(control.X(), control.Y(), control.W(), control.H());
				else if (look.Has("inactive_label_color"))
					button = new ConnectionButton(control.X(), control.Y(), control.W(), control.H(), look);
				else
					button = new Fl_Button(control.X(), control.Y(), control.W(), control.H());
				Fl_Pixmap *pixmap = MakeGlyph(node);

				if (!pixmap)
					button->copy_label(owner.Label().c_str());

				look.Apply(button);

				if (Text(node, "label") == "symbol")
					button->labeltype(FL_SYMBOL_LABEL);

				if (pixmap)
					pixmap->label(button);

				if (owner.ButtonMode() == ButtonControl::Radio)
					button->type(FL_RADIO_BUTTON);
				else if (owner.ButtonMode() == ButtonControl::Toggle)
					button->type(FL_TOGGLE_BUTTON);

				if (owner.Holds())
					button->when(FL_WHEN_CHANGED);

				if (node.Get("pressed") && node.Get("pressed")->AsBool())
					button->value(1);

				button->callback(ButtonChanged, &owner);

				return new FltkButton(button, pixmap);
			}

			void ListClicked(Fl_Widget *, void *data)
			{
				static_cast<ListChoosingButtonControl *>(data)->Clicked();
			}

			ControlView *MakeListChoosingButton(PanelControl &control, const Spumoni::JSON &node)
			{
				Fl_Button *button = new Fl_Button(control.X(), control.Y(), control.W(), control.H());
				button->copy_label(Text(node, "text").c_str());
				FltkTheme::For(control, "ListChoosingButton", node, "", FltkTheme::SizeLabel).Apply(button);
				button->callback(ListClicked, static_cast<ListChoosingButtonControl *>(&control));

				return new FltkButton(button);
			}

			void FileClicked(Fl_Widget *widget, void *data)
			{
				static_cast<FileChoosingButtonControl *>(data)->Clicked(static_cast<Fl_Button *>(widget)->value() != 0);
			}

			ControlView *MakeFileChoosingButton(PanelControl &control, const Spumoni::JSON &node)
			{
				Fl_Button *button = new Fl_Button(control.X(), control.Y(), control.W(), control.H());
				button->copy_label(Text(node, "text").c_str());
				FltkTheme::For(control, "FileChoosingButton", node, "", FltkTheme::SizeLabel).Apply(button);

				if (control.Toggles())
					button->type(FL_TOGGLE_BUTTON);

				button->callback(FileClicked, static_cast<FileChoosingButtonControl *>(&control));

				return new FltkButton(button);
			}

			ControlView *MakeNotebook(PanelControl &control, const Spumoni::JSON &node)
			{
				Fl_Tabs *tabs = new Fl_Tabs(control.X(), control.Y(), control.W(), control.H());
				FltkTheme::For(control, "Notebook", node).Apply(tabs);

				return new FltkTabs(tabs, FltkTheme::For(control, "NotebookPage", node));
			}

			bool Flag(const Spumoni::JSON *node, bool fallback)
			{
				if (!node)
					return fallback;

				if (node->GetType() == Spumoni::JSON::Boolean)
					return node->AsBool();

				return PanelControl::NumberOf(node, fallback ? 1 : 0) != 0;
			}

			ControlView *MakeScrollArea(PanelControl &control, const Spumoni::JSON &node)
			{
				const bool horizontal = Flag(node.Get("horizontal"), true);
				const bool vertical = Flag(node.Get("vertical"), false);
				Fl_VirtualScrollArea *area;

				if (horizontal && !vertical)
					area = new ClassicHorizontalScroll(control.X(), control.Y(), control.W(), control.H());
				else
					area = new Fl_VirtualScrollArea(control.X(), control.Y(), control.W(), control.H());
				area->Show(horizontal, vertical, Flag(node.Get("always"), false));
				area->scrollbar.slider(FL_PLASTIC_UP_BOX);
				area->hscrollbar.slider(FL_PLASTIC_UP_BOX);
				FltkTheme::For(control, "VirtualScrollArea", node).Apply(area);

				return new FltkScrollArea(area);
			}

			ViewRegistry::Entry s_ColorPicker("ColorPicker", &MakeColorPicker);
			ViewRegistry::Entry s_Knob("Knob", &MakeKnob);
			ViewRegistry::Entry s_Slider("Slider", &MakeSlider);
			ViewRegistry::Entry s_CheckBox("CheckBox", &MakeCheckBox);
			ViewRegistry::Entry s_EtchedFrame("EtchedFrame", &MakeEtchedFrame);
			ViewRegistry::Entry s_Label("Label", &MakeLabel);
			ViewRegistry::Entry s_RadioButton("RadioButton", &MakeRadioButton);
			ViewRegistry::Entry s_Spinner("Spinner", &MakeSpinner);
			ViewRegistry::Entry s_TextEntry("TextEntry", &MakeTextEntry);
			ViewRegistry::Entry s_Choice("Choice", &MakeChoice);
			ViewRegistry::Entry s_Button("Button", &MakeButton);
			ViewRegistry::Entry s_ListChoosingButton("ListChoosingButton", &MakeListChoosingButton);
			ViewRegistry::Entry s_FileChoosingButton("FileChoosingButton", &MakeFileChoosingButton);
			ViewRegistry::Entry s_Notebook("Notebook", &MakeNotebook);
			ViewRegistry::Entry s_ScrollArea("VirtualScrollArea", &MakeScrollArea);
		}

		void FltkView::PopupChoice(Fl_Choice &choice, const Fl_Widget &anchor)
		{
			if (!choice.menu())
				return;

			Fl_Widget_Tracker tracker(&choice);
			MenuChoice *menu = dynamic_cast<MenuChoice *>(&choice);
			const MenuChoice::Items shown = menu ? menu->Bound : MenuChoice::Items();
			const Fl_Menu_Item *picked = choice.menu()->pulldown(anchor.x(), anchor.y(), anchor.w(), anchor.h(),
			                                                    choice.mvalue(), &choice);
			if (!picked || tracker.deleted())
				return;

			if (!shown || shown == menu->Bound)
			{
				choice.picked(picked);
				return;
			}

			const double value = shown->Rows[picked - &shown->Menu[0]].first;
			const Spiral::Data::ControlValue::Rows &current = menu->Bound->Rows;
			for (size_t i = 0; i < current.size(); ++i)
				if (current[i].first == value)
				{
					choice.picked(choice.menu() + i);
					return;
				}
		}
	}
}
