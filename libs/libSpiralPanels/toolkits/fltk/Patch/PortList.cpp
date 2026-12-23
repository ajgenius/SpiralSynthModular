// SPDX-License-Identifier: GPL-2.0-or-later
#include "Patch.h"
#include "FltkView.h"
#include "FltkTheme.h"
#include "JSON.h"
#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Pack.H>
#include <FL/Fl_Pixmap.H>
#include "ClassicScroll.h"
#include <FL/Fl_Scroll.H>
#include <FL/fl_draw.H>
#include <FL/fl_utf8.h>
#include <FL/Fl_Tooltip.H>
#include <algorithm>
#include <sstream>
#include <cstdio>
#include <vector>

namespace Spiral
{
	namespace Panels
	{
		namespace
		{
			class RouteButton: public Fl_Button
			{
			public:
				RouteButton(int x, int y, const char *name): Fl_Button(x, y, 85, 20, "None"), m_Name(name),
					m_FullTip("Connect to JACK to edit routes")
				{
					copy_tooltip(m_FullTip.c_str());
				}

				void Routes(const std::vector<std::string> &peers, bool attached)
				{
					const std::string hint = "Connect to JACK to edit routes";
					std::string tip = attached ? m_Name : hint;

					if (attached && peers.empty())
						tip += "\nNone";
					for (size_t i = 0; i < peers.size(); ++i)
						tip += "\n" + peers[i];
					if (tip != m_FullTip)
					{
						m_FullTip = tip;
						const bool hovering = Fl_Tooltip::current() == this;

						if (hovering)
							Fl_Tooltip::exit(this);
						copy_tooltip(hovering ? WrapTip(tip).c_str() : tip.c_str());
						if (hovering)
							Fl_Tooltip::enter(this);
					}

					m_Count.clear();
					if (peers.size() > 1)
					{
						std::ostringstream count;
						count << " (+" << peers.size() - 1 << ")";
						m_Count = count.str();
					}

					const std::string caption = (peers.empty() ? "None" : peers.front()) + m_Count;
					if (caption != label())
						copy_label(caption.c_str());
				}

				int handle(int event)
				{
					if (event == FL_ENTER)
					{
						const std::string tip = WrapTip(m_FullTip);
						if (tip != tooltip())
							copy_tooltip(tip.c_str());
					}

					if (event == FL_KEYDOWN && (Fl::event_key() == FL_Down || Fl::event_key() == FL_Enter ||
							Fl::event_key() == FL_KP_Enter))
					{
						do_callback();
						return 1;
					}

					return Fl_Button::handle(event);
				}

			protected:
				void draw()
				{
					draw_box(value() ? fl_down(box()) : box(), color());
					fl_font(labelfont(), labelsize());
					fl_color(labelcolor());
					const int width = w() - 22;
					std::string name(label());
					name.erase(name.size() - m_Count.size());

					if (fl_width((name + m_Count).c_str()) > width)
					{
						const std::string ending = "…" + m_Count;
						while (!name.empty() && fl_width((name + ending).c_str()) > width)
						{
							size_t end = name.size() - 1;
							while (end && (static_cast<unsigned char>(name[end]) & 0xc0) == 0x80)
								--end;
							name.erase(end);
						}

						name += "…";
					}

					fl_push_clip(x() + 3, y(), width, h());
					fl_draw((name + m_Count).c_str(), x() + 3, y() + (h() + fl_height()) / 2 - fl_descent());
					fl_pop_clip();
					const int left = x() + w() - 14, top = y() + h() / 2 - 2;
					fl_line(left, top, left + 3, top + 3, left + 6, top);
					fl_line(left + 1, top, left + 3, top + 2, left + 5, top);

					if (Fl::focus() == this)
						draw_focus();
				}

			private:
				static std::string WrapTip(const std::string &text)
				{
					std::string tip;
					const int limit = Fl_Tooltip::wrap_width();
					const Fl_Font font = fl_font();
					const Fl_Fontsize size = fl_size();
					fl_font(Fl_Tooltip::font(), Fl_Tooltip::size());
					size_t first = 0;

					for (size_t pos = 0; pos < text.size();)
					{
						const int n = fl_utf8len(text[pos]);
						const size_t next = std::min(text.size(), pos + (n > 0 ? n : 1));

						if (text[pos] == '\n')
							first = next;
						else if (pos > first && fl_width(text.data() + first, int(next - first)) > limit)
						{
							tip += '\n';
							first = pos;
						}

						tip.append(text, pos, next - pos);
						pos = next;
					}

					fl_font(font, size);
					return tip;
				}

				std::string m_Name, m_Count, m_FullTip;
			};


			class FltkPorts: public FltkView, public virtual PortsView
			{
			public:
				FltkPorts(Fl_Scroll *scroll, Fl_Pack *outputs, Fl_Pack *inputs, PortListControl &control,
						const FltkLook &label, const FltkLook &button):
					FltkView(scroll), m_Scroll(scroll), m_Control(control), m_LabelLook(label), m_ButtonLook(button)
				{
					m_Packs[0] = outputs;
					m_Packs[1] = inputs;
				}

				void SetPortCount(int column, int count, const std::string &labelFormat)
				{
					std::vector<Fl_Box *> &labels = m_Labels[column];
					std::vector<Fl_Button *> &buttons = m_Buttons[column];
					Fl_Pack *pack = m_Packs[column];
					const int x = column == 0 ? 0 : 95;

					while ((int)buttons.size() > count && !buttons.empty())
					{
						pack->remove(labels.back());
						pack->remove(buttons.back());
						delete labels.back();
						delete buttons.back();
						labels.pop_back();
						buttons.pop_back();
					}

					while ((int)buttons.size() < count)
					{
						const int n = (int)buttons.size();
						char text[64];
						std::snprintf(text, sizeof(text), labelFormat.c_str(), m_Control.PortNumber(n));
						Fl_Box *label = new Fl_Box(x, n * 30, 90, 10);
						label->copy_label(text);
						m_LabelLook.Apply(label);
						pack->add(label);
						Fl_Button *button;

						if (m_Control.HasRouteMenu())
							button = new RouteButton(x, n * 30 + 10, text);
						else
						{
							button = new Fl_Button(x, n * 30 + 10, 90, 20, "None");
							button->type(FL_TOGGLE_BUTTON);
						}

						m_ButtonLook.Apply(button);
						button->callback(Clicked, this);
						pack->add(button);
						labels.push_back(label);
						buttons.push_back(button);
					}

					pack->size(pack->w(), count * 30);
					const int limit = std::max(0, 30 * std::max(PortCount(0), PortCount(1)) - m_Scroll->h());
					if (m_Scroll->yposition() > limit)
						m_Scroll->scroll_to(m_Scroll->xposition(), limit);
					pack->redraw();
					m_Scroll->redraw();
				}

				int PortCount(int column) const
				{
					return (int)m_Buttons[column].size();
				}

				void SetPort(int column, int index, const std::string &name, bool connected)
				{
					if (index < 0 || index >= (int)m_Buttons[column].size())
						return;

					Fl_Button *button = m_Buttons[column][index];
					button->value(connected);
					button->copy_label(name.empty() ? "None" : name.c_str());
					button->redraw();
					m_Packs[column]->redraw();
				}

				void SetRoutes(int column, int index, const std::vector<std::string> &peers, bool attached)
				{
					static_cast<RouteButton *>(m_Buttons[column][index])->Routes(peers, attached);
				}

				int ChooseRoute(int column, int index, const std::vector<std::string> &labels)
				{
					FltkView anchor(m_Buttons[column][index]);
					return Dialogs::Get() ? Dialogs::Get()->ChooseFromAt(labels, anchor) : -1;
				}

			private:
				static void Clicked(Fl_Widget *widget, void *data)
				{
					FltkPorts *self = static_cast<FltkPorts *>(data);

					for (int column = 0; column < 2; ++column)
					{
						for (size_t n = 0; n < self->m_Buttons[column].size(); ++n)
						{
							if (self->m_Buttons[column][n] == widget)
							{
								self->m_Control.Clicked(column, (int)n, static_cast<Fl_Button *>(widget)->value() != 0);

								return;
							}
						}
					}
				}

				Fl_Scroll *m_Scroll;
				Fl_Pack *m_Packs[2];
				std::vector<Fl_Box *> m_Labels[2];
				std::vector<Fl_Button *> m_Buttons[2];
				PortListControl &m_Control;
				FltkLook m_LabelLook;
				FltkLook m_ButtonLook;
			};

			ControlView *MakePortList(PanelControl &control, const Spumoni::JSON &node)
			{
				Fl_Scroll *scroll = new ClassicScroll(control.X(), control.Y(), control.W(), control.H());
				FltkTheme::For(control, "PortList", node).Apply(scroll);
				scroll->box(FL_NO_BOX);
				Fl_Pack *outputs = new Fl_Pack(control.X() + 10, control.Y(), 85, control.H());
				outputs->end();
				Fl_Pack *inputs = new Fl_Pack(control.X() + 105, control.Y(), 85, control.H());
				inputs->end();
				scroll->end();

				return new FltkPorts(scroll, outputs, inputs, static_cast<PortListControl &>(control),
					FltkTheme::For(control, "PortListLabel", node),
					FltkTheme::For(control,
						static_cast<PortListControl &>(control).HasRouteMenu() ? "Choice" : "PortListButton",
						node));
			}

			ViewRegistry::Entry s_PortList("PortList", &MakePortList);
		}
	}
}
