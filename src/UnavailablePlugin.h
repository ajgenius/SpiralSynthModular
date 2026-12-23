#ifndef UNAVAILABLE_PLUGIN_H
#define UNAVAILABLE_PLUGIN_H

#include "SpiralPlugin.h"
#include "PatchDescription.h"
#include <string>

// Stand-in for a plugin id the host could not create. The state the host
// found for it under the file contract is kept as it was and given back
// on save. Ports are whatever the known layout and the wires need.
class UnavailablePlugin : public SpiralPlugin
{
public:
	explicit UnavailablePlugin(int pluginId);
	virtual void Execute();
	virtual void Describe(Spiral::Core::Description &d);
	virtual void Apply(Spiral::Core::Description::Reader &r);

	void SetSavedName(const std::string &name) { m_SavedName = name; }
	std::string SavedName() const;
	int InputCount() const { return m_PluginInfo.NumInputs; }
	int OutputCount() const { return m_PluginInfo.NumOutputs; }
	void EnsurePorts(int inputs, int outputs);
	void SetDefinition(const Spiral::Core::DeviceDescription &device, const std::string &title,
		const Spiral::Core::ObjectDescription &object);
	void SavePresentation(Spiral::Core::ObjectDescription &object) const;
	const Spiral::Core::DeviceDescription &Definition() const { return m_Definition; }
	virtual void RestoreUnavailablePorts(int inputs, int outputs)
	{
		EnsurePorts(inputs, outputs);
	}

private:
	void ApplyKnownLayout();

	Spiral::Core::DeviceDescription m_Definition;
	std::map<std::string, Spiral::Core::StateValue> m_PanelState;
	std::string m_Collapsed;
	int m_PluginId;
	Spiral::Core::Description m_State;
	std::string m_SavedName;
};

#endif
