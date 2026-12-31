/*  LADSPAPlugin.h
 *  Copyleft (C) 2001 David Griffiths <dave@pawfal.org>
 *  LADSPA Plugin by Nicolas Noble <nicolas@nobis-crew.org>
 *  Modified by Mike Rawes <myk@waxfrenzy.org>
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
*/

#ifndef __ladspa_plugin_h__
#define __ladspa_plugin_h__

#include <map>
#include <config.h>

#include <ladspa.h>

#include "Device.h"
#include "LADSPAInfo.h"

struct PortSetting
{
	float Min;
	float Max;
	bool  Clamp;
	float LogBase;     // >1.0 -> Logarithmic, otherwise linear
	bool  Integer;
};
struct PortValue
{
	float Value;
	bool  Connected;
};
struct StepInputs
{
	int Trigger, Gate, Length;
};
struct InputSetting
{
	float Min, Max, Default;
	bool  Clamp, Limit, Enabled;
};
enum PortField { Minimum, Maximum, ClampFlag, DefaultValue, EnabledFlag, LimitFlag };
struct PortStart
{
	PortField Field;
	int       Port;
	float     Value;
};

template <class PropertyClass, class ValueType, ValueType Spiral::Core::NumericPropertyValue::*Member>
class PortSettings
{
public:
	Spiral::Core::VectorProperty List;

	size_t size() const
	{
		return const_cast<Spiral::Core::VectorProperty &>(List).size();
	}

	ValueType &operator[](size_t n)
	{
		return ((PropertyClass *)List[n])->Value.*Member;
	}

	PropertyClass &At(size_t n)
	{
		return *(PropertyClass *)List[n];
	}

	void push_back(ValueType v)
	{
		List.Adopt(Make(v));
	}

	void clear()
	{
		while (List.size())
			List.RemoveLast();
	}

	void resize(size_t n)
	{
		while (List.size() > n)
			List.RemoveLast();
		while (List.size() < n)
			push_back(ValueType());
	}

private:
	static PropertyClass *Make(ValueType v);
};

template <> inline Spiral::Core::FloatProperty *
PortSettings<Spiral::Core::FloatProperty, Spiral::Core::FloatType,
	&Spiral::Core::NumericPropertyValue::AsFloat>::Make(Spiral::Core::FloatType v)
{
	return new Spiral::Core::FloatProperty(DefaultLinearFlags, v, -0x7FFFFF, 0x7FFFFF, 0.0001f, 0.01f);
}

template <> inline Spiral::Core::ToggleProperty *
PortSettings<Spiral::Core::ToggleProperty, bool, &Spiral::Core::NumericPropertyValue::AsBoolean>::Make(bool v)
{
	return new Spiral::Core::ToggleProperty(Spiral::Core::Property::WriteOnly, v);
}

typedef PortSettings<Spiral::Core::FloatProperty, Spiral::Core::FloatType,
	&Spiral::Core::NumericPropertyValue::AsFloat>
	PortFloats;
typedef PortSettings<Spiral::Core::ToggleProperty, bool, &Spiral::Core::NumericPropertyValue::AsBoolean> PortFlags;

class LADSPAPlugin : public Spiral::Core::Device, public HostedPlugin, public StablePortLayout
{
public:
	// Built into the host: registered with the device registry, no module.
	static const Spiral::Core::DeviceClass &Class();

	LADSPAPlugin();
	virtual ~LADSPAPlugin();

	virtual PluginInfo &Initialise(const HostInfo *Host);
	virtual void Execute();
	virtual void Reset();
	virtual bool Forget();
	virtual Repair *StartRepair();
	virtual void ExecuteCommands();
	virtual bool CommandMovesPorts();
	virtual void Describe(Spiral::Core::Description &d);
	virtual void Apply(Spiral::Core::Description::Reader &r);
	virtual void Migrate(Spiral::Core::Description &d);

	static bool IsSavedSetting(const std::string &name);
	unsigned long  GetUniqueID() { return m_UniqueID; }
	const LADSPA_Descriptor *EffectDescriptor() const { return m_PlugDesc; }
	bool HasEffect()
	{
		return m_PlugDesc != NULL;
	}

	float LegacyGain() const { return m_LegacyGain; }
	void GainTransferred()
	{
		m_LegacyGain = 1.0f;
	}

	virtual void RestoreUnavailablePorts(int inputs, int outputs);
	virtual bool InputOffered(int port);
	const char    *GetName() { return (const char *)m_Name; }
	// Virtual, and defined in the module that owns m_LADSPAInfo. An inline body
	// here makes every caller reference that static directly, and the editor
	// module is dlopened RTLD_LOCAL, so the DSP module's statics are not its to
	// read. Through the vtable the editor needs no symbol from us at all.
	virtual const std::vector<LADSPAInfo::PluginEntry> &GetMenuList() const;
	const char    *GetMaker() { return (const char *)m_Maker; }
	int GetPage()
	{
		return AsSigned(m_Page);
	}

	bool GetUpdateInputs()
	{
		return AsBoolean(m_UpdateInputs);
	}

	unsigned long  GetInputPortCount() { return m_InputPortCount; }
	unsigned long GetUnconnectedInputs()
	{
		return AsUnsigned(m_UnconnectedInputs);
	}

	const char    *GetInputPortName(unsigned long p)
	{
		if (!m_OutData.InputPortNames || p >= m_MaxInputPortCount)
			return "";
		return (const char *)(m_OutData.InputPortNames + p * 256);
	}
	PortSetting GetInputPortSetting(unsigned long p)
	{
		PortSetting empty = { -1.0f, 1.0f, true, 0.0f, false };
		if (!m_OutData.InputPortSettings || p >= m_MaxInputPortCount)
			return empty;
		return m_OutData.InputPortSettings[p];
	}
	float          GetInputPortDefault(unsigned long p)
	{
		if (!m_OutData.InputPortDefaults || p >= m_MaxInputPortCount)
			return 0.0f;
		return m_OutData.InputPortDefaults[p];
	}
	PortValue GetInputPortValue(unsigned long p)
	{
		PortValue empty = { 0.0f, false };
		if (!m_OutData.InputPortValues || p >= m_MaxInputPortCount)
			return empty;
		return m_OutData.InputPortValues[p];
	}

	enum GUICommands
	{
		NONE,
		SETPAGE,
		SELECTPLUGIN,
		CLEARPLUGIN,
		SETUPDATEINPUTS,
		SETDEFAULT,
		SETMIN,
		SETMAX,
		SETCLAMP,
		SETLIMIT,
		SETPORTENABLED,
		OFFERCONTROLS,
		FOLLOWSTEPS,
		CONSIDERPLUGIN,
		CONSIDERWIRES,
		CONSIDERVALUE,
		SETREACHED,
		SETFAMILY,
		STARTED
	};

	virtual bool     GeneratePanel(std::string &Document);
	virtual unsigned PanelGeneration();
	virtual bool     DescribeHosted(std::vector<std::string> &lines);
	virtual void     OutputsWired(unsigned ports) { m_OutputsWired.store(ports, SSMCompat::Relaxed); }

	virtual WireRule Wires() const { return m_KeepsWires ? Reconnected : Dropped; }
	virtual int      MovedInput(int port) const;
	virtual int      MovedOutput(int port) const;

private:
	bool SwitchPlugin(unsigned long id);
	void MatchPorts(unsigned long id, std::vector<int> &inputs, std::vector<int> &outputs) const;
	std::vector<InputSetting> Settings();
	void NoteStarts();
	void LoadStarts(const std::vector<PortStart> &starts);
	unsigned Changed(size_t port);
	bool Takes(unsigned long id, int port, float value) const;
	void Keep(int port, unsigned fields, const InputSetting &setting);
	std::string Losses(unsigned long id, bool wiresOnly);
	void WordSwitch(const std::string &text);
	void AddFamily(unsigned long id);
	void SetFamily(const char *text);
	void ConsiderPlugin(unsigned long id, bool wiresOnly);
	void ConsiderValue(int port, float value);
	void SetReached(int port, float value);
	bool UpdatePlugin(unsigned long UniqueID);
	bool SelectPlugin(unsigned long UniqueID);
	void ClearPlugin(void);
	void ResetPortSettings(void);
	void ClearPortSettings();
	void SyncPortFlags(void);
	void LimitFixedRanges();
	void ReadNamedPorts(Spiral::Core::Description::Reader &r);
	void SetGUIExports(void);
	void SyncPortTypes(void);

	bool m_SSMPluginReset;

	const LADSPA_Descriptor     *m_PlugDesc;
	std::vector<LADSPA_Data*>    m_LADSPABufVec;
	class Revival;
	LADSPA_Handle                m_PlugInstHandle;

	std::vector<int>        m_PortID;
	PortFloats              m_InputPortMin;
	PortFloats              m_InputPortMax;
	PortFlags               m_InputPortClamp;
	PortFlags               m_InputPortLimit;
	PortFlags               m_InputPortEnabled;
	std::vector<unsigned>   m_MissingFields;
	PortFloats              m_InputPortDefault;

	int             m_Version;
	float           m_LegacyGain;
	Spiral::Core::Description m_Unresolved;

	static LADSPAInfo          *m_LADSPAInfo;
	static int                  InstanceCount;

	unsigned long   m_PluginIndex;
	unsigned long   m_UniqueID;
	Spiral::Core::UnsignedProperty m_UniqueIDShown;
	Spiral::Core::SignedProperty   m_Page;
	Spiral::Core::SignedProperty   m_PanelMode;
	Spiral::Core::ToggleProperty   m_UpdateInputs;

	unsigned long   m_MaxInputPortCount;
	unsigned long   m_InputPortCount;
	char            m_Name[256];
	char            m_Maker[256];

	Spiral::Core::UnsignedProperty m_UnconnectedInputs;

	struct OutputChannelData
	{
		char         *InputPortNames;
		PortSetting  *InputPortSettings;
		PortValue    *InputPortValues;
		float        *InputPortDefaults;
	};

	struct InputChannelData
	{
		unsigned long UniqueID;
		int           Page;
		bool          UpdateInputs;
		unsigned long InputPortIndex;
		float         InputPortDefault;
		float         InputPortMin;
		float         InputPortMax;
		bool          InputPortClamp;
		bool          InputPortLimit;
		bool          InputPortEnabled;
		StepInputs    Steps;
		char          Family[512];
	};

	OutputChannelData     m_OutData;

	struct PanelChannelData
	{
		float        *Mins;
		float        *Maxs;
		bool         *Clamps;
		bool         *Limits;
		float        *Values;
		bool         *Connected;
		bool         *Enabled;
		int           Page;
		int           Mode;
		unsigned      Generation;
		unsigned      Wiring;
		unsigned long PanelID;
		bool          Picked;
		int           Step;
	};

	PanelChannelData      m_PanelData;
	bool                  m_OwnPanel;
	std::string           m_Collection;
	StepInputs            m_Steps;
	int                   m_Step;
	bool                  m_GateOpen, m_TriggerHigh;
	std::vector<InputSetting>  m_Starts;
	std::vector<unsigned long> m_Family;
	std::vector<float>    m_FamilyReach, m_Reach;
	std::vector<unsigned> m_Kept;
	std::vector<int>      m_MovedInputs, m_MovedOutputs;
	std::map<std::string, std::pair<unsigned, InputSetting> > m_Aside;
	bool                  m_KeepsWires;
	unsigned long         m_Reached;
	SSMCompat::Atomic<unsigned> m_OutputsWired;
	char                  m_SwitchWarning[512];
	void LoadPanelRules();
	void FollowSteps(const StepInputs &inputs);
	void CountSteps();
	void RefreshPanelData();
	void UsePorts();
	void PanelChanged()
	{
		m_PanelData.Generation++;
	}

	InputChannelData      m_InData;
};

#endif // __ladspa_plugin_h__
