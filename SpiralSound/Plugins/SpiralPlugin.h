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
	
	// execute the audio
	virtual void        Execute()=0;
	// run the commands from the GUI
	virtual void        ExecuteCommands() {}
	// create the GUI, do not store the pointer - it wont be threadsafe to use it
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

class ChannelHandler
{
public:
    enum Type{INPUT,OUTPUT,OUTPUT_REQUEST};

    ChannelHandler();
    ~ChannelHandler();

    // only call these from the audio thread

	// don't call Register*() when the audio thread is running
    void     RegisterData(const string &ID, Type t, void *pData, int size);
    void     Register(const string &ID, bool* pData,  Type t=ChannelHandler::INPUT)    
		{ RegisterData(ID, t,(bool*)pData,sizeof(bool)); }
    void     Register(const string &ID, char* pData,  Type t=ChannelHandler::INPUT)    
		{ RegisterData(ID, t,(char*)pData,sizeof(char)); }
    void     Register(const string &ID, int* pData,   Type t=ChannelHandler::INPUT)    
		{ RegisterData(ID, t,(int*)pData,sizeof(int)); }
    void     Register(const string &ID, long* pData,   Type t=ChannelHandler::INPUT)    
		{ RegisterData(ID, t,(long*)pData,sizeof(long)); }
    void     Register(const string &ID, short* pData, Type t=ChannelHandler::INPUT)    
		{ RegisterData(ID, t,(short*)pData,sizeof(short)); }
    void     Register(const string &ID, float* pData, Type t=ChannelHandler::INPUT)    
		{ RegisterData(ID, t,(float*)pData,sizeof(float)); }
    void     Register(const string &ID, double* pData, Type t=ChannelHandler::INPUT)    
		{ RegisterData(ID, t,(double*)pData,sizeof(double)); }
    
	void     UpdateDataNow();
		
	bool     IsCommandWaiting() { return m_Command[0]; }
	char     GetCommand() { return m_Command[0]; }
	
	// use bulk transfers to copy variable and large sized data to the gui
	void	 SetupBulkTransfer(void *source) { m_BulkSrc=source; }
	
    // only call these from the gui thread
    // the ID comes from the order the channel is registered in
    void          GetData(const string &ID, void *data);
    const bool    GetBool(const string &ID)              { bool t; GetData(ID,&t); return t; }
    const char    GetChar(const string &ID)              { char t; GetData(ID,&t); return t; }
    const int     GetInt(const string &ID)               { int t; GetData(ID,&t); return t; }
    const long    GetLong(const string &ID)              { long t; GetData(ID,&t); return t; }
    const short   GetShort(const string &ID)             { short t; GetData(ID,&t); return t; }
    const float   GetFloat(const string &ID)             { float t; GetData(ID,&t); return t; }
    const double  GetDouble(const string &ID)            { double t; GetData(ID,&t); return t; }

    void          SetData(const string &ID, void *s);
    void          Set(const string &ID, const bool& s)     { SetData(ID,(void*)&s); }
    void          Set(const string &ID, const char& s)     { SetData(ID,(void*)&s); }
    void          Set(const string &ID, const int& s)      { SetData(ID,(void*)&s); }
    void          Set(const string &ID, const long& s)     { SetData(ID,(void*)&s); }
    void          Set(const string &ID, const short& s)    { SetData(ID,(void*)&s); }
    void          Set(const string &ID, const float& s)    { SetData(ID,(void*)&s); }
    void          Set(const string &ID, const double& s)   { SetData(ID,(void*)&s); }

	void          SetCommand(char command);

	// initialises the data from the audio side to the internal buffers
	void          FlushChannels();
	
	////////////////////////////////////////////
	// This is useful for getting data from the audio side immediately,
	// as it will block until complete, and for larger amounts of data, as
	// it won't be doing the copy every update.
		
	void 		  RequestChannelAndWait(const string &ID);
			
	///////////////////////////////////////////		
	// Use for copying large variable sized data very infrequently.
	// uses an OUTPUT_REQUEST channel as a transfer buffer.
	// Send the size needed to the gui down another channel.
	// This can be a slowww function, as it can take many audio updates
	// to complete, depending on the size of the buffer channel and the 
	// total size of the transfer.
	
	void 		  BulkTransfer(const string &ID, void *dest, int size);
	
	// delays for one or more updates. use for syncing commands
	void          Wait();
	
private:

    class Channel
    {
    public:
        Channel(Type t) { type=t; }

        Type type;
        void *data_buf;
        int   size;
        void *data;
		bool requested;
		bool updated;
    };

    map<string,Channel*> m_ChannelMap;
	char m_Command[2];
	
	bool m_UpdateIndicator;
	
	void *m_BulkSrc;
	
	int   m_BulkSize;
	int   m_BulkPos;
	string m_BulkID;
	
    pthread_mutex_t* m_Mutex;	
};

#endif
