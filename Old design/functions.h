#include <cstring>
#include <cctype>
#include <thread>
#include <chrono>
#include <algorithm>
#include <iterator>
#include <csignal>
#include <fstream>
#include <cmath>
#include <sstream> //std::stringstream
#include <iostream>
#include <cstdlib>
#include <string>
#include <stdlib.h>
#include <iomanip>
#include <ctime>
#include <vector>
#include <list>
#include <getopt.h>
#include <signal.h>
#include <time.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <inttypes.h>
#include <ctype.h>
#include <stdbool.h>
#include <linux/input.h>
#include <linux/kernel.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/poll.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <curl/curl.h>
#include <mqtt/async_client.h>
#include <mqtt/topic.h>
#include <mqtt/types.h>
#include <mqtt/ssl_options.h>
//==================================================================================================================================

//==================================================================================================================================


//==================================================================================================================================

//==================================================================================================================================
class MahanPI	{
	public :
		unsigned short	jal_year ;
		unsigned char	jal_mon ;
		unsigned char	jal_day ;
		unsigned short	hijri_year ;
		unsigned char	hijri_mon ;
		unsigned char	hijri_day ;
		unsigned char	day_of_week;		
		unsigned char	dst ;
		unsigned long	current_time;
		unsigned long	daysSinceEpoch;
		unsigned long	readn;
		unsigned long	StepperConter ;
		unsigned short	id[4];
		unsigned char	MasterPlayBackVolume ;
		unsigned char	MasterMicVolume ;
		int				fd_key ;
		int				fd_key_gpiokey ;
		int				KeyPressed ;
		long			KeyPressedTime;
		long			_KeyPressedTime;
		char			cpuserial[20];
		char			ip[20];
		char			mac[22];
		char			hardware[30];
		char			buf[1024];
		char			play_status_str[20] ;
		bool			ThreadContinue;
		bool			FirstRun;
		bool			PIMSPlaying;
		bool			SIP_Enabled ;
		bool			SIP_Hook_On;
		unsigned char	SIP_Transport;
		unsigned int	PIMS_ID;
		unsigned int	PIMS_NextID;
		unsigned short	MenuID ;
		
		std::vector<std::string> AllowedNumbers;
		time_t			tnow;
		time_t			t_keypad;
		time_t			tmp_time;
		struct			tm *timeinfo ;
		pid_t			pid;
		pid_t			sid ;
		string			NextPTimeName ;
		string			message;
		string			sip_user ;
		string			sip_password;
		string			sip_server;
		string			sip_port;
		string			SipCallerID ;
		string			SipCallerName ;
		
		
		void			init(void);
		void			JalaliCal(void);
		string			GetDayOfWeek(void);
		string			executecmd(const char * _cmd, bool checkresult);
		void			getcpuid(void);
		int				GetIP(void);
		void			download_file(const char * dw_url);
		int				init_lradc(void);
		int				read_key(void);
		void			gpio_init(unsigned short pin_number , unsigned char gpio_mode , bool gpio_activelow);
		void			gpio_write(unsigned short pin_number , unsigned char gpio_state);
		string			GetConfigValue(const char *param ) ;
		string			GetHardWareSetup(const char *param ) ;
		void			Relay_On(void) ;
		void			Relay_Off(void) ;
		void			SetMasterPlayBackVolume(unsigned char _desired_volume_value) ;
		void			SetMasterMicVolume(unsigned char _desired_volume_value) ;
		void			PlayPIMSFile( char * _file_address , unsigned char _pims_desired_volume , unsigned long _pims_desired_loop ) ;
		void			StopMPlayer(bool turnoff_relay);
		void			MPlayerNextTrack(void);
		void			MPlayerPreviousTrack(void);
		void			VolumeStepUP(void) ;
		void			VolumeStepDown(void) ;
		void			MPVControl(bool _command) ;
		void			SipRegister(void) ;
		void			SipUnregister(void) ;
		int				SipProcessCall(void) ;
		int				SipCheckStatus(void) ;
		int				SipAnswerCall(void) ;
		void			SipTerminateCall(void) ;
		
	private :
		FILE*			mplayerpipe ;
		FILE*			mpvpipe ;
		int				mplayer_fifo_fd ;
		int				mpv_fifo_fd ;
		unsigned short	Relay_GPIO ;
		
		void			Send2mplayer(const char *_cmd) ;
		void			Send2mpv( const char *_cmd ) ;
		string			FloatTimeToString(double time) ;
		void			RemoveLastLinesFromFile( const char * fileaddr , int linecounts ) ;
		void			ConfigLinesFromFile( const char * fileaddr , int linecounts ) ;
		void			AppendToFile( const char * fileaddr , const char * linestr ) ;
		bool			CheckKernelProcessAlive( const char * _processname ) ;
};

//==================================================================================================================================

//==================================================================================================================================