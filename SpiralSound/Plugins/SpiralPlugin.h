/*  SpiralSound
 *  Copyleft (C) 2002 David Griffiths <dave@pawfal.org>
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

#include <vector>
#include <map>
#include <string>
#include <iostream>
#include <pthread.h>
#include <math.h>
#include <FL/Fl.h>
#include <FL/Fl_Group.h>
#include "../Sample.h"

#ifndef SPIRALPLUGIN
#define SPIRALPLUGIN

#define SpiralGUIType Fl_Group

static const float MAX_FREQ = 13000;

class ChannelHander;

struct PluginInfo
{
	string Name;
	int Width;
	int Height;
	int NumInputs;
	int NumOutputs;
	vector<string> PortTips;
	vector<int> PortTypes;
	char BitMap[40][40][3]; 
};

struct HostInfo
{
	int    BUFSIZE;	
	int    FRAGSIZE;  
	int    FRAGCOUNT; 	
	int    SAMPLERATE;
	string OUTPUTFILE;
	string MIDIFILE;
	int    POLY;
	int    GUI_COLOUR;
};

/////////////////////////////////////////////////////////////////////

class ChannelHandler;

class SpiralPlugin
{
public:
	SpiralPlugin();
	virtual ~SpiralPlugin();
		
	virtual PluginInfo& Initialise(const HostInfo *Host);
	virtual void        Execute()=0;
	virtual SpiralGUIType*  CreateGUI()=0;
	
	// stream the plugins state
	virtual void	    StreamOut(ostream &s)=0;
	virtual void	    StreamIn(istream &s)=0;
	
	// stuff here gets saved in filename_files directory
	// you must return true if this feature is used.
	virtual bool	    SaveExternalFiles(const string &Dir) { return false; }
	virtual void	    LoadExternalFiles(const string &Dir) {}	

	const HostInfo*     GetHostInfo() { return m_HostInfo; }
	bool                GetOutput(unsigned int n, Sample **s);
	bool                SetInput(unsigned int n, const Sample *s);
	const Sample*       GetInput(unsigned int n) { return m_Input[n]; }
	string 				GetName() { return m_PluginInfo.Name; }

	void UpdatePluginInfoWithHost();
	void SetUpdateInfoCallback(int ID, void(*s)(int, void *));
	void SetUpdateCallback(void (*s)(void*,bool m)) { cb_Update=s; }
	void SetParent(void *s) { m_Parent=s; }
	void SetInPortType(PluginInfo &pinfo, int port, Sample::SampleType type);    
    void SetOutPortType(PluginInfo &pinfo, int port, Sample::SampleType type);

	void UpdateChannelHandler();
	 
    ChannelHandler *GetChannelHandler() { return m_AudioCH; }
	
protected:
	
    ChannelHandler *m_AudioCH;

	void  SetOutput(int n,int p, float s) 
		{ if (m_Output[n]) m_Output[n]->Set(p,s); }
		
	float GetInput(int n,int p)  
		{ if (m_Input[n]) return (*m_Input[n])[p]; else return 0.0; }
		
	void  SetOutputPitch(int n,int p, float s) 
		{ if (m_Output[n]) m_Output[n]->Set(p,(s/MAX_FREQ*2)-1.0f); }
		
	float GetInputPitch(int n,int p)  
		{ if (m_Input[n]) return ((*m_Input[n])[p]+1.0f)*MAX_FREQ/2; else return 0.0; }

	void  MixOutput(int n,int p, float s) 
		{ if (m_Output[n]) m_Output[n]->Set(p,s+(*m_Output[n])[p]); }
	
	bool InputExists(int n) { return m_Input[n]!=NULL; }
	bool OutputExists(int n) { return m_Output[n]!=NULL; }	

	void AddOutput();
	void RemoveOutput();
	void RemoveAllOutputs();

	void AddInput();
	void RemoveInput();
	void RemoveAllInputs();
		
	// the ID number assigned to us by ssm
	int GetID() { return m_HostID; }
	
	Sample* GetOutputBuf(int n) { return m_Output[n]; }	
	
	const HostInfo *m_HostInfo;
	PluginInfo      m_PluginInfo;
	int             m_Version;
		
	// needed for jack
	void (*cb_Update)(void*o ,bool m);	
	void  *m_Parent;
	
private:

	vector<const Sample*> m_Input;
	vector<Sample*> m_Output;

	void (*UpdateInfo)(int n,void *);	
	int    m_HostID;	
};

/////////////////////////////////////////////////////////////////////
// ChannelHander
// Allows non blocking communication between a plugin's audio and gui
// threads using double buffered data
//
// -- procedure from plugin's perspective --
// audio side:
// A. registers pointers to all it's state data - using templates
// B. before each update, gets the channel manager to update all it's state data
//    (done in the base spiralplugin class)
//
// GUI side:
// On each get/set of data, calls the threadchannels class with the corresponding
// channel ID (was going to use strings, but too many strcmps will be slow).
//
// -- internal mutex handling --
// each data item has a pointer to the actual data - this can ONLY be used in the
// update data function (called from the audio thread when it's ready) for reading
// OR writing.
// the gui thread side uses a copy of this data which is updated from the update function
// from the pointer to the actual audio thread data.
// if during the update function the data is mutex locked from the gui side (uses
// mutex_try_lock), it is left (will have to check how much this happens and for how long).
// The audio thread also has to designate each channel as input or output, so the update
// func knows whether to copy the audio data to the gui or vice versa.
// The get/set functions should be called from the gui side, and use blocking mutex_locks.

class ChannelHandler
{
public:
    enum Type{INPUT,OUTPUT};

    ChannelHandler();
    ~ChannelHandler();

    // only call these from the audio thread
    void     UpdateDataNow();

    void     RegisterData(const string &ID, Type t, void *pData, int size);
    void     Register(const string &ID, bool* pData,  Type t=ChannelHandler::INPUT)    
		{ RegisterData(ID, t,(bool*)pData,sizeof(bool)); }
    void     Register(const string &ID, char* pData,  Type t=ChannelHandler::INPUT)    
		{ RegisterData(ID, t,(char*)pData,sizeof(char)); }
    void     Register(const string &ID, int* pData,   Type t=ChannelHandler::INPUT)    
		{ RegisterData(ID, t,(int*)pData,sizeof(int)); }
    void     Register(const string &ID, short* pData, Type t=ChannelHandler::INPUT)    
		{ RegisterData(ID, t,(short*)pData,sizeof(short)); }
    void     Register(const string &ID, float* pData, Type t=ChannelHandler::INPUT)    
		{ RegisterData(ID, t,(float*)pData,sizeof(float)); }
    void     Register(const string &ID, double* pData, Type t=ChannelHandler::INPUT)    
		{ RegisterData(ID, t,(double*)pData,sizeof(double)); }

	bool     IsCommandWaiting() { return m_Command[0]; }
	char     GetCommand() { return m_Command[0]; }

    // only call these from the gui thread
    // the ID comes from the order the channel is registered in
    void          GetData(const string &ID, void *data);
    const bool    GetBool(const string &ID)              { bool t; GetData(ID,&t); return t; }
    const char    GetChar(const string &ID)              { char t; GetData(ID,&t); return t; }
    const int     GetInt(const string &ID)               { int t; GetData(ID,&t); return t; }
    const short   GetShort(const string &ID)             { short t; GetData(ID,&t); return t; }
    const float   GetFloat(const string &ID)             { float t; GetData(ID,&t); return t; }
    const double  GetDouble(const string &ID)            { double t; GetData(ID,&t); return t; }

    void          SetData(const string &ID, void *s);
    void          Set(const string &ID, const bool& s)     { SetData(ID,(void*)&s); }
    void          Set(const string &ID, const char& s)     { SetData(ID,(void*)&s); }
    void          Set(const string &ID, const int& s)      { SetData(ID,(void*)&s); }
    void          Set(const string &ID, const short& s)    { SetData(ID,(void*)&s); }
    void          Set(const string &ID, const float& s)    { SetData(ID,(void*)&s); }
    void          Set(const string &ID, const double& s)   { SetData(ID,(void*)&s); }

	void          SetCommand(char command);

	// initialises the data from the audio side to the internal buffers
	void          FlushChannels();
	
private:

    class Channel
    {
    public:
        Channel(Type t) { type=t; }

        Type type;
        void *data_buf;
        int   size;
        void *data;
    };

    map<string,Channel*> m_ChannelMap;
	char m_Command[2];
	
    pthread_mutex_t* m_Mutex;	
};

#endif
