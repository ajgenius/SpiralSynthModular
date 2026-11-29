// Copyright (C) 2003 David Griffiths <dave@pawfal.org>
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program; if not, write to the Free Software
// Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.

#include "ChannelHandler.h"
#include "Finite.h"
#include <unistd.h>
#include <stdlib.h>
#include <memory.h>

using namespace std;
using namespace Spiral::Core;

//#define CHANNEL_DEBUG

static const unsigned int COMMAND_QUEUE_LENGTH = 16;

ChannelHandler::ChannelHandler() :
m_UpdateIndicator(false),
m_Pending(false),
m_Changes(0),
m_Commands(NULL)
{
	m_Mutex = new pthread_mutex_t;
	m_Command[0]=0;
	m_Command[1]=0;
	m_Frame=0;
	m_BulkSrc=NULL;
	m_BulkSize=0;
	m_BulkPos=-1;
	pthread_mutex_init(m_Mutex,NULL);
}

ChannelHandler::~ChannelHandler()
{
    for(map<string,Channel*>::iterator i=m_ChannelMap.begin();
        i!=m_ChannelMap.end(); i++)
    {
		free(i->second->data_buf);
        delete i->second;
    }
	delete m_Commands;

    pthread_mutex_destroy(m_Mutex);
	delete m_Mutex;
}

///////////////////////////////////////////////////////////////

void ChannelHandler::UpdateDataNow(unsigned long frame)
{
	#ifdef CHANNEL_DEBUG
	cerr<<"Started update"<<endl;
	#endif
	// make sure the command is cleared even if 
	// we can't get a lock on the data
	m_Command[0]=0;

    if (pthread_mutex_trylock(m_Mutex) == 0)
    {
		#ifdef CHANNEL_DEBUG
		cerr<<"Got lock"<<endl;
		#endif
		
		m_UpdateIndicator=!m_UpdateIndicator;

		if (!m_Command[1]) TakeCommand();

        for(size_t c=0; c<m_Order.size(); c++)
        {
			map<string, Channel*>::iterator i=m_Order[c];
			Channel *ch = i->second;

            switch (ch->type)
			{
				case TABLE:
					ch->FlushTable();
					break;

				case INPUT :
            	{
					#ifdef CHANNEL_DEBUG
					cerr<<"memcpy input channel: ["<<i->first<<"]"<<endl;
					#endif
	               	memcpy(ch->data,ch->data_buf,ch->used);
					ch->editPending = false;
            	} break;
				
				case OUTPUT :
			    {
					#ifdef CHANNEL_DEBUG
					cerr<<"memcpy output channel: ["<<i->first<<"]"<<endl;
					#endif
            	    memcpy(ch->data_buf,ch->data,ch->used);
            	} break;
				
				// one off request type
				case OUTPUT_REQUEST :
			    {
					if (m_BulkID==i->first && ch->requested)
					{
						if (m_BulkPos!=-1)
						{
							// doing a bulk transfer
							if (m_BulkPos+ch->size>m_BulkSize)
							{
								// last transfer
								#ifdef CHANNEL_DEBUG
								cerr<<"memcpy (last) bulk output channel: ["<<i->first<<"]"<<endl;
								cerr<<"pos:"<<m_BulkPos<<" size:"<<m_BulkSize<<" chsize:"<<ch->size<<endl;
								#endif
								memcpy(ch->data_buf,((char*)m_BulkSrc)+m_BulkPos,m_BulkSize-m_BulkPos);
								m_BulkPos=-1;
							}
							else
							{
								#ifdef CHANNEL_DEBUG
								cerr<<"memcpy bulk output channel: ["<<i->first<<"]"<<endl;
								cerr<<"pos:"<<m_BulkPos<<" size:"<<m_BulkSize<<endl;
								#endif
								memcpy(ch->data_buf,((char*)m_BulkSrc)+m_BulkPos,ch->size);
								m_BulkPos+=ch->size;
							}							
							ch->updated=true;
							ch->requested=false;
						}					
					}
					else
					{
						// normal request transfer
		           	    if (ch->requested)
						{					
							#ifdef CHANNEL_DEBUG
							cerr<<"memcpy output channel: ["<<i->first<<"]"<<endl;
							#endif
							memcpy(ch->data_buf,ch->data,ch->size);
							ch->updated=true;
							ch->requested=false;
						}
					}
            	} break;
			}
        }
		
		if (m_Pending)
		{
			m_Pending=false;
			++m_Changes;
		}

		m_Command[0]=m_Command[1];
		// make sure the command only lasts one update
		m_Command[1]=0;
		m_Frame=frame;
		
        pthread_mutex_unlock(m_Mutex);
			//cerr<<"audio out mutex"<<endl;
	
		//cerr<<"Update succeeded"<<endl;
    }
    else
    {
        //cerr<<"Couldn't get lock"<<endl;
    }	
	
	#ifdef CHANNEL_DEBUG
	cerr<<"Ended update"<<endl;
	#endif
}

void ChannelHandler::RegisterByteSnapshot(const string &ID)
{
	RegisterData(ID, TABLE, NULL, 0, 'B');
}

void ChannelHandler::PublishBytes(const string &ID, string &bytes)
{
	map<string,Channel*>::iterator i = m_ChannelMap.find(ID);
	if (i == m_ChannelMap.end() || i->second->kind != 'B') return;
	i->second->pendingBytes.swap(bytes);
	i->second->tablePending = true;
}

bool ChannelHandler::ReadByteSnapshot(const string &ID, vector<unsigned char> &bytes)
{
	map<string,Channel*>::iterator i = m_ChannelMap.find(ID);
	if (i == m_ChannelMap.end() || i->second->kind != 'B') return false;

	pthread_mutex_lock(m_Mutex);
	try
	{
		const string &snapshot = i->second->bytes;
		bytes.assign(snapshot.begin(), snapshot.end());
	}
	catch (...)
	{
		pthread_mutex_unlock(m_Mutex);
		throw;
	}
	pthread_mutex_unlock(m_Mutex);
	return true;
}

void ChannelHandler::RegisterTable(const string &ID)
{
	RegisterData(ID, TABLE, NULL, 0, 't');
}

void ChannelHandler::PublishTable(const string &ID, vector<double> &cells)
{
	map<string,Channel*>::iterator i = m_ChannelMap.find(ID);
	if (i == m_ChannelMap.end() || i->second->type != TABLE)
		return;

	i->second->pendingCells.swap(cells);
	i->second->tablePending = true;
}

bool ChannelHandler::ReadTable(const string &ID, unsigned long &revision, vector<double> &cells)
{
	map<string,Channel*>::iterator i = m_ChannelMap.find(ID);
	if (i == m_ChannelMap.end() || i->second->type != TABLE)
		return false;

	Channel &ch = *i->second;
	pthread_mutex_lock(m_Mutex);
	const bool changed = revision != ch.tableRevision;
	if (changed)
	{
		try
		{
			cells = ch.cells;
			revision = ch.tableRevision;
		}
		catch (...)
		{
			pthread_mutex_unlock(m_Mutex);
			throw;
		}
	}
	pthread_mutex_unlock(m_Mutex);
	return changed;
}

void ChannelHandler::SetUsed(const string &ID, int bytes)
{
    map<string,Channel*>::iterator i=m_ChannelMap.find(ID);
    if (i!=m_ChannelMap.end())
        i->second->used = bytes < 0 ? 0 : bytes > i->second->size ? i->second->size : bytes;
}

void ChannelHandler::RegisterIndexInput(const string &ID, unsigned int *data, unsigned int count)
{
	RegisterData(ID, INPUT, data, sizeof(*data), 'i');
	m_ChannelMap[ID]->indexCount = count;
	m_ChannelMap[ID]->retainPending = true;
}

void ChannelHandler::RegisterBoundedFloatInput(const string &ID, float *data, float maximum)
{
	RegisterBoundedFloatInput(ID, data, 0.0f, maximum);
}

void ChannelHandler::RegisterBoundedFloatInput(const string &ID, float *data, float minimum, float maximum,
                                              bool retainPending)
{
	Register(ID, data, INPUT);
	Channel &ch = *m_ChannelMap[ID];
	ch.floatMinimum = minimum;
	ch.floatMaximum = maximum;
	ch.retainPending = retainPending;
}

void ChannelHandler::RegisterFloatInput(const string &ID, float *data, bool (*accepts)(float))
{
	Register(ID, data, INPUT);
	m_ChannelMap[ID]->acceptsFloat = accepts;
}

// Validate before replacing the pending edit, even if the audio thread has not
// yet observed it. Byte-range writes must validate the resulting whole value.
bool ChannelHandler::Channel::StoreInput(int offset, const void *source, int count)
{
	if (indexCount)
	{
		unsigned int index;
		if (size != sizeof(index))
			return false;

		memcpy(&index, data_buf, sizeof(index));
		memcpy(reinterpret_cast<char *>(&index) + offset, source, count);
		if (index >= indexCount)
			return false;
	}
	else if (acceptsFloat || floatMaximum >= 0.0f)
	{
		float candidate;
		if (size != sizeof(candidate))
			return false;

		memcpy(&candidate, data_buf, sizeof(candidate));
		memcpy(reinterpret_cast<char *>(&candidate) + offset, source, count);
		if (acceptsFloat ? !acceptsFloat(candidate) : !InKnobRange(candidate, floatMinimum, floatMaximum))
			return false;
	}

	editPending = retainPending;
	memcpy(static_cast<char *>(data_buf) + offset, source, count);
	return true;
}

void ChannelHandler::RegisterData(const string &ID, Type t,void* pData, int size, char kind)
{
    // probably don't need to lock here, as if get/set are called before
    // the channels have been set up they won't work anyway, but...
    //pthread_mutex_lock(m_Mutex);

	#ifdef CHANNEL_DEBUG
	cerr<<"Registering ["<<ID<<"] "<<pData<<" as "<<size<<" bytes big"<<endl;
	#endif

    map<string,Channel*>::iterator i=m_ChannelMap.find(ID);
    if (i!=m_ChannelMap.end())
    {
        cerr<<"Channel with ID ["<<ID<<"] already exists"<<endl;
    }

    Channel *NewCh=new Channel(t);
	NewCh->data_buf  = malloc(size);
#ifdef CHANNEL_DEBUG
	cerr<<"Registered ["<<ID<<"] "<<NewCh->data_buf<<" "<<size<<endl;
#endif
    NewCh->size      = size;
    NewCh->used      = size;
    NewCh->data      = pData;
	NewCh->kind      = kind;
	NewCh->requested = false;
	NewCh->updated   = false;
    if (size) memcpy(NewCh->data_buf,NewCh->data,size);
    pair<map<string,Channel*>::iterator,bool> placed=m_ChannelMap.insert(make_pair(ID,NewCh));
    if (placed.second) m_Order.push_back(placed.first);
    else placed.first->second=NewCh;

    //pthread_mutex_unlock(m_Mutex);
}

/////////////////////////////////////////////////////////////////////////

void ChannelHandler::GetData(const string &ID, void *data)
{
    map<string,Channel*>::iterator i=m_ChannelMap.find(ID);
    if (i==m_ChannelMap.end())
    {
        cerr<<"ChannelHandler: Channel ["<<ID<<"] does not exist"<<endl;
        return;
    }

    if (!data)
    {
        cerr<<"ChannelHandler: Can't copy data to uninitialised mem"<<endl;
        return;
    }

    pthread_mutex_lock(m_Mutex);
    if (i->second->type==OUTPUT || i->second->type==OUTPUT_REQUEST)
    {
        memcpy(data,i->second->data_buf,i->second->size);
    }
    else
    {
        cerr<<"ChannelHandler: Tried to Get() data registered as input"<<endl;
    }//cerr<<"unlock 1"<<endl;
    pthread_mutex_unlock(m_Mutex);
}

void ChannelHandler::ReplaceData(const std::string &ID, void *pData, int size)
{
    map<string,Channel*>::iterator i=m_ChannelMap.find(ID);
    if (i==m_ChannelMap.end())
    {
        cerr<<"ChannelHandler: Channel ["<<ID<<"] does not exist"<<endl;
        return;
    }

    pthread_mutex_lock(m_Mutex);
    i->second->data = pData;
    i->second->editPending = false;
    i->second->size = size;
    i->second->used = size;
    free(i->second->data_buf);
    i->second->data_buf = malloc(size);
    memcpy(i->second->data_buf,i->second->data,size);
    pthread_mutex_unlock(m_Mutex);
}

void ChannelHandler::SetString(const std::string &ID, const char* s)  
{ 	
	char tmp[4096] = {0};
	// copy the string into a buffer of the correct size
	strncpy(tmp,s,sizeof(tmp)-1);
	SetTypedData(ID, tmp, 's');
}
        
void ChannelHandler::SetData(const string &ID, void *s)
{
	SetTypedData(ID, s, 0);
}

void ChannelHandler::SetTypedData(const string &ID, const void *s, char kind, long integer)
{
    map<string,Channel*>::iterator i=m_ChannelMap.find(ID);
    if (i==m_ChannelMap.end())
    {
        cerr<<"ChannelHandler: Channel ["<<ID<<"] does not exist"<<endl;
        return;
    }

	// Typed callers must not turn low bytes of a float or a wide integer into a choice.
	unsigned int index;
	if (i->second->indexCount && kind)
	{
		if (kind != 'i' || static_cast<unsigned long>(integer) >= i->second->indexCount)
			return;
		index = static_cast<unsigned int>(integer);
		s = &index;
	}

	float narrowed;
	if (i->second->floatMaximum >= 0.0f && kind)
	{
		if (kind == 'd')
		{
			const double value = *static_cast<const double *>(s);
			if (!InKnobRange(value, static_cast<double>(i->second->floatMinimum), static_cast<double>(i->second->floatMaximum)))
				return;
			narrowed = static_cast<float>(value);
			s = &narrowed;
		}
		else if (kind != 'f')
			return;
	}

//cerr<<"lock 2"<<endl;
    pthread_mutex_lock(m_Mutex);
//cerr<<"lock 2 ok"<<endl;
    if (i->second->type==INPUT)
    {
#ifdef CHANNEL_DEBUG
		cerr<<"setting "<<i->second->data_buf<<" from "<<s<<" "<<i->second->size<<endl;
#endif
        if (i->second->StoreInput(0, s, i->second->size))
            m_Pending=true;
    }
    else
    {
        cerr<<"ChannelHandler: Tried to Set() data registered as output"<<endl;
    }//cerr<<"unlock 2"<<endl;
    pthread_mutex_unlock(m_Mutex);
}

void ChannelHandler::SetCommand(char command)
{
	pthread_mutex_lock(m_Mutex);
	m_Command[1]=command;
	pthread_mutex_unlock(m_Mutex);	
}

void ChannelHandler::RegisterCommand(const string &name, char command, const vector<string> &channels, const string &types)
{
	pthread_mutex_lock(m_Mutex);
	if (!m_Commands) m_Commands=new CommandRingBuffer(sizeof(CommandRingBuffer::Command)*COMMAND_QUEUE_LENGTH);
	NamedCommand &named=m_NamedCommands[name];
	named.Command=command;
	named.Channels=channels;
	named.Types=types;
	pthread_mutex_unlock(m_Mutex);
}

bool ChannelHandler::CommandArguments(const string &name, vector<string> &channels, string *types) const
{
	map<string,NamedCommand>::const_iterator named=m_NamedCommands.find(name);
	if (named==m_NamedCommands.end()) return false;
	channels=named->second.Channels;
	if (types)
	{
		*types=named->second.Types;
		// A command that declares no types takes each argument as its
		// channel was registered, so a whole number sent to a real channel
		// arrives as a real one. '?' is a channel registered untyped.
		for (unsigned int n=types->size(); n<channels.size(); n++)
		{
			map<string,Channel*>::const_iterator i=m_ChannelMap.find(channels[n]);
			*types+=i!=m_ChannelMap.end() && i->second->kind ? i->second->kind : '?';
		}
	}
	return true;
}

bool ChannelHandler::SendCommand(const CommandRingBuffer::Command &command)
{
	if (!m_Commands) return false;
	return m_Commands->Send(command);
}

void ChannelHandler::TakeCommand()
{
	CommandRingBuffer::Command command;
	if (!m_Commands || !m_Commands->Get(command)) return;
	map<string,NamedCommand>::iterator named=m_NamedCommands.find(command.Name);
	if (named==m_NamedCommands.end()) return;

	for (unsigned int n=0; n<command.Size() && n<named->second.Channels.size(); n++)
	{
		map<string,Channel*>::iterator i=m_ChannelMap.find(named->second.Channels[n]);
		if (i==m_ChannelMap.end() || i->second->type!=INPUT) continue;
		Channel *ch=i->second;
		if ((ch->acceptsFloat || ch->floatMaximum >= 0.0f || ch->indexCount) && command.Types[n] != ch->kind) continue;
		switch (command.Types[n])
		{
			case 'i':
			{
				int value=command.GetInt(n);
				if (ch->size==sizeof(int)) ch->StoreInput(0, &value, sizeof(int));
				else if (ch->size==sizeof(char)) *(char*)ch->data_buf=(char)value;
				else if (ch->size==sizeof(long)) { long wide=value; memcpy(ch->data_buf,&wide,sizeof(long)); }
			} break;
			case 'f':
			{
				float value=command.GetFloat(n);
				if (ch->size==sizeof(float)) ch->StoreInput(0, &value, sizeof(float));
				else if (ch->size==sizeof(double)) { double wide=value; memcpy(ch->data_buf,&wide,sizeof(double)); }
			} break;
			case 's':
			{
				const char *text=command.GetString(n);
				if (text && ch->size>0)
				{
					strncpy((char*)ch->data_buf,text,ch->size-1);
					((char*)ch->data_buf)[ch->size-1]=0;
				}
			} break;
		}
	}
	m_Pending=true;
	m_Command[1]=named->second.Command;
}

void ChannelHandler::FlushChannels()
{
	pthread_mutex_lock(m_Mutex);
	
	for(map<string, Channel*>::iterator i=m_ChannelMap.begin();
       i!=m_ChannelMap.end(); i++)
    {
		Channel *ch = i->second;
		// A patch restore can flush before the audio thread consumes a validated edit.
		if (ch->type == TABLE)
			ch->FlushTable();
		else if (ch->size && !ch->editPending)
			memcpy(ch->data_buf, ch->data, ch->size);
    }
	
	pthread_mutex_unlock(m_Mutex);	
}

void ChannelHandler::RequestChannelAndWait(const string &ID)
{
	map<string,Channel*>::iterator i=m_ChannelMap.find(ID);
    if (i==m_ChannelMap.end())
    {
        cerr<<"ChannelHandler: Channel ["<<ID<<"] does not exist"<<endl;
        return;
    }
	
	if (i->second->type!=OUTPUT_REQUEST)
    {
        cerr<<"ChannelHandler: Trying to request ["<<ID<<"] which is not a requestable channel"<<endl;
        return;
    }
	
	pthread_mutex_lock(m_Mutex);
	i->second->requested=true;
	pthread_mutex_unlock(m_Mutex);	
	
	bool ready=false;
	while (!ready)
	{
		usleep(10); // random amount of time :)
		pthread_mutex_lock(m_Mutex);
		ready=i->second->updated;
		pthread_mutex_unlock(m_Mutex);	
	}
	
	pthread_mutex_lock(m_Mutex);
	i->second->requested=false;
	i->second->updated=false;
	pthread_mutex_unlock(m_Mutex);	
}

void ChannelHandler::BulkTransfer(const string &ID, void *dest, int size)
{
	map<string,Channel*>::iterator i=m_ChannelMap.find(ID);
    if (i==m_ChannelMap.end())
    {
        cerr<<"ChannelHandler: Channel ["<<ID<<"] does not exist"<<endl;
        return;
    }
		
	if (i->second->type!=OUTPUT_REQUEST)
    {
        cerr<<"ChannelHandler: Trying to bulk transfer on ["<<ID<<"] which is not a OUTPUT_REQUEST channel"<<endl;
        return;
    }
	
	m_BulkPos=0;
	m_BulkSize = size;
	m_BulkID = ID;
	
	int pos=0;
	int buffersize=i->second->size;
	
	// fill up the destination buffer
	while (m_BulkPos!=-1)
	{
		RequestChannelAndWait(ID);
		if (pos+buffersize>size)
		{
			// last copy
			char *tempbuf = (char*)malloc(buffersize);
			GetData(ID,(void*)tempbuf);
			memcpy(((char*)dest)+pos,(void*)tempbuf,size-pos);
			free(tempbuf);
		}
		else
		{
			GetData(ID,((char*)dest)+pos);
		}		
		pos+=buffersize;
	}
}

void ChannelHandler::Wait()
{	
	bool current;
	bool last;
	
	for (int n=0; n<2; n++)
	{
		pthread_mutex_lock(m_Mutex);
		current=m_UpdateIndicator;
		last=m_UpdateIndicator;
		pthread_mutex_unlock(m_Mutex);
	
		while (current==last)
		{
			usleep(10);
			pthread_mutex_lock(m_Mutex);
			current=m_UpdateIndicator;
			pthread_mutex_unlock(m_Mutex);
		}	
	}
}

int ChannelHandler::ChannelSize(const string &ID, Type *t)
{
	map<string,Channel*>::iterator i=m_ChannelMap.find(ID);
	if (i==m_ChannelMap.end()) return -1;
	if (t) *t=i->second->type;
	return i->second->size;
}

int ChannelHandler::ChannelUsed(const string &ID)
{
	map<string,Channel*>::iterator i=m_ChannelMap.find(ID);
	return i==m_ChannelMap.end() ? -1 : i->second->used;
}

char ChannelHandler::ChannelKind(const string &ID)
{
	map<string,Channel*>::iterator i=m_ChannelMap.find(ID);
	return i==m_ChannelMap.end() ? 0 : i->second->kind;
}

bool ChannelHandler::FloatBounds(const string &ID, float &minimum, float &maximum) const
{
	map<string,Channel*>::const_iterator i=m_ChannelMap.find(ID);
	if (i==m_ChannelMap.end() || i->second->floatMaximum < 0.0f) return false;
	minimum=i->second->floatMinimum;
	maximum=i->second->floatMaximum;
	return true;
}

unsigned int ChannelHandler::IndexCount(const string &ID) const
{
	map<string,Channel*>::const_iterator i=m_ChannelMap.find(ID);
	return i==m_ChannelMap.end() ? 0 : i->second->indexCount;
}

void ChannelHandler::ChannelNames(vector<string> &names) const
{
	for (map<string,Channel*>::const_iterator i=m_ChannelMap.begin(); i!=m_ChannelMap.end(); ++i)
		names.push_back(i->first);
}

bool ChannelHandler::Peek(const string &ID, int offset, void *dest, int size)
{
	map<string,Channel*>::iterator i=m_ChannelMap.find(ID);
	if (i==m_ChannelMap.end() || offset<0 || offset+size>i->second->size) return false;
	pthread_mutex_lock(m_Mutex);
	memcpy(dest,((char*)i->second->data_buf)+offset,size);
	pthread_mutex_unlock(m_Mutex);
	return true;
}

// Return a refused edit to the GUI without overwriting a newer request.
// A busy GUI leaves the original request for the next device service cycle.
void ChannelHandler::RejectIntEdit(const string &ID, int requested, int actual)
{
	map<string,Channel*>::iterator it = m_ChannelMap.find(ID);
	if (it == m_ChannelMap.end() || it->second->type != INPUT || it->second->size != sizeof(int)) return;
	if (pthread_mutex_trylock(m_Mutex)) return;
	if (!memcmp(it->second->data_buf, &requested, sizeof(int)))
		memcpy(it->second->data_buf, &actual, sizeof(int));
	pthread_mutex_unlock(m_Mutex);
}

bool ChannelHandler::SetDataAt(const string &ID, int offset, const void *src, int size)
{
	map<string,Channel*>::iterator i=m_ChannelMap.find(ID);
	if (i==m_ChannelMap.end() || i->second->type!=INPUT || offset<0 || size<0 ||
	    offset>i->second->size || size>i->second->size-offset)
		return false;

	pthread_mutex_lock(m_Mutex);
	const bool stored = i->second->StoreInput(offset, src, size);
	if (stored) m_Pending=true;
	pthread_mutex_unlock(m_Mutex);
	return stored;
}
