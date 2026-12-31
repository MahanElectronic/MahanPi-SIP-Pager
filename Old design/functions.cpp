using namespace std;

#include "functions.h"
//==================================================================================================================================

//==================================================================================================================================
#define u3_dir_gpio 384
#define u3_step_gpio 385
#define u3_sleep_gpio 386
#define u3_reset_gpio 387
#define u3_ms3_gpio 388
#define u3_ms2_gpio 389
#define u3_ms1_gpio 390
#define u3_enable_gpio 391
#define u4_dir_gpio 392
#define u4_step_gpio 393
#define u4_sleep_gpio 394
#define u4_reset_gpio 395
#define u4_ms3_gpio 396
#define u4_ms2_gpio 397
#define u4_ms1_gpio 398
#define u4_enable_gpio 399
//==================================================================================================================================

//==================================================================================================================================

//==================================================================================================================================

//==================================================================================================================================

//==================================================================================================================================

#define gpio_high	1
#define gpio_low	0
#define gpio_input	0
#define gpio_output 1
#define BITS_PER_LONG (sizeof(long) * 8)
#define NBITS(x) ((((x)-1)/BITS_PER_LONG)+1)
#define OFF(x)  ((x)%BITS_PER_LONG)
#define LONG(x) ((x)/BITS_PER_LONG)
#define test_bit(bit, array) ((array[LONG(bit)] >> OFF(bit)) & 1)
//==================================================================================================================================
#define ARRAY_SIZE(arr) (sizeof(arr) / sizeof((arr)[0]))
#define _mpv_stop false
#define _mpv_start true
//==================================================================================================================================
string PrePlayList[] = {
	"/home/mahan/media/playlists/azan/pre_sobh.m3u",
	"/home/mahan/media/playlists/azan/pre_sunrise.m3u",
	"/home/mahan/media/playlists/azan/pre_dhohr.m3u",
	"/home/mahan/media/playlists/azan/pre_asr.m3u",
	"/home/mahan/media/playlists/azan/pre_sunset.m3u",
	"/home/mahan/media/playlists/azan/pre_maghrib.m3u",
	"/home/mahan/media/playlists/azan/pre_isha.m3u"
};
//==================================================================================================================================
void MahanPI::init() 	{
	ThreadContinue = true ;			//Calcultation based on the GPS data not the sql
	FirstRun = true ;
	PIMSPlaying = false ;
	SIP_Hook_On = false ;
	PIMS_ID = 0 ;
	PIMS_NextID = 0 ;
	MenuID = 0 ;
	StepperConter = 0 ;
	mplayer_fifo_fd = -1 ;
	mplayerpipe = NULL ;
	mpvpipe = NULL ;
	memset( ip , 0x00 , 20 ) ;
	memset( mac , 0x00 , 22 ) ;
	memset( cpuserial , 0x00 , 20 ) ;
	memset( hardware , 0x00 , 30 ) ;
	
		
	Relay_GPIO = strtol( GetHardWareSetup( "Relay_GPIO" ).c_str() , NULL , 10 ) ;
	SIP_Enabled = strtol( GetConfigValue( "sip_enable" ).c_str() , NULL , 10 ) ;
	message = GetConfigValue( "sip_transport" ) ;
	SIP_Transport = 0 ;
	if( message.find( "UDP" ) || message.find( "udp") )
		SIP_Transport = 1 ;
	if( message.find( "TCP" ) || message.find( "tcp") )
		SIP_Transport = 2 ;
	if( message.find( "TLS" ) || message.find( "tls") )
		SIP_Transport = 3 ;
	
	sip_user = GetConfigValue( "sip_user" ) ;
	sip_password = GetConfigValue( "sip_password" ) ;
	sip_server = GetConfigValue( "sip_server" ) ;
	sip_port = GetConfigValue( "sip_port" ) ;
	//std::cout << "Relay GPIO number is: " << to_string( Relay_GPIO )  << std::endl;
	//gpio_init( Relay_GPIO , gpio_output ) ;
	//gpio_write( Relay_GPIO , gpio_low ) ;
		
	MasterPlayBackVolume = strtol( GetConfigValue( "master_playback_volume" ).c_str() , NULL , 10 ) ;
	SetMasterPlayBackVolume( MasterPlayBackVolume ) ;
	MasterMicVolume = strtol( GetConfigValue( "master_mic_volume" ).c_str() , NULL , 10 ) ;
	SetMasterMicVolume( MasterMicVolume ) ;
	putenv( "QWS_DISPLAY=LinuxFb:/dev/fb0" );
	init_lradc() ;
	getcpuid() ;
	GetIP() ;
	sprintf( play_status_str , "00:00:00.0" ) ;
}
//==================================================================================================================================

//==================================================================================================================================

//==================================================================================================================================

//==================================================================================================================================
string MahanPI::GetDayOfWeek(void)	{
	string res_str ;
	
	switch ( day_of_week )	{
		case 1:
			res_str = "شنبه" ;
			break ;
		case 2:
			res_str = "یک شنبه" ;
			break ;
		case 4:
			res_str = "دو شنبه" ;
			break ;
		case 8:
			res_str = "سه شنبه" ;
			break ;
		case 16:
			res_str = "چهار شنبه" ;
			break ;
		case 32:
			res_str = "پنج شنبه" ;
			break ;
		case 64:
			res_str = "جمعه" ;
			break ;
		default:
			res_str = "عدم دریافت" ;		
	}
	
	return res_str ;
}
//==================================================================================================================================
void MahanPI::JalaliCal()	{
    unsigned short TotalDay , DifDay , Gre_year ;
	unsigned char	dow ;
	
	tnow = time(0) ;
	timeinfo = localtime(&tnow) ;
	
	daysSinceEpoch = tnow / (60 * 60 * 24) ;
	current_time = timeinfo->tm_sec ;
	current_time += ((unsigned long) timeinfo->tm_min) * 60 ;
	current_time += ((unsigned long) timeinfo->tm_hour) * 3600 ;
		
	TotalDay = timeinfo->tm_yday + 1 ;
	Gre_year = timeinfo->tm_year + 1900 ;
	
	if(TotalDay > 79)  {   
        jal_year = Gre_year - 621 ;
        DifDay = TotalDay - 79 ;
        if((DifDay < 186) && (DifDay > 1))  {
            dst = 1 ;
        }else{
			dst = 0 ;
		}
        
        if(DifDay <= 186)    {
            if((DifDay%31) == 0)    {
                jal_mon = DifDay / 31 ;
                jal_day = 31 ;
            }else   {
                jal_mon = (DifDay / 31) + 1 ;
                jal_day = DifDay % 31 ;
            };
        }else   {
            DifDay -= 186 ;
            if((DifDay % 30) == 0)  {
                jal_mon = (DifDay / 30) + 6 ;
                jal_day = 30 ;
            }else   {
                jal_mon = (DifDay / 30) + 7 ;
                jal_day = DifDay % 30 ;
            };
        };
        
    }else   {
        jal_year = Gre_year - 622 ;
        DifDay = TotalDay ;
        if(((Gre_year - 1) % 4) == 0)  
                    DifDay += 11 ;
        else    
                    DifDay += 10 ;
        
        if((DifDay % 30) == 0) {
            jal_mon = (DifDay / 30) + 9 ;
            jal_day = 30 ;
        }else   {
            jal_mon = (DifDay / 30) + 10 ;
            jal_day = DifDay % 30 ;
        };
    };
		
	dow = (timeinfo->tm_wday + 8) % 7 ;			//adjust to our week days order	
	day_of_week = (1 << dow) ;
	
	return ;
}
//==================================================================================================================================
string MahanPI::executecmd(const char * _cmd, bool checkresult)	{
	string cmd_res = "";
	char rdbuf[2048] ;
	FILE* gwfp = popen( _cmd, "r");
    if (!gwfp)
    {
        //std::cerr << "Couldn't execute command: " << _cmd ;
		pclose(gwfp) ;
        return "";
    }else if(checkresult == true)	{
		cmd_res = "" ;
		memset( rdbuf , 0x00 , 2048 ) ;
		while( fgets(rdbuf, 2048, gwfp) ) 	{
			cmd_res += rdbuf ;
			memset( rdbuf , 0x00 , 2048 ) ;
		};
		//std::cout << "command: " << _cmd << " ; result: " << cmd_res << std::endl;
	}
	pclose(gwfp) ;
	return cmd_res;
}
//==================================================================================================================================
void MahanPI::getcpuid(void)
{    
	char	*pch , *pch2 , filebuf[2048] ;
	int index = 0 ;
	FILE *gci = fopen("/proc/cpuinfo","r") ;
	if(gci == NULL) 	{
		return;
	}
	readn = fread(filebuf,1,sizeof(filebuf),gci);
	if(readn > 1)	{	
		pch = strstr(filebuf,"Serial") ;
		pch2 = strstr(pch,": ") ;
		do{
			cpuserial[index] = pch2[index+2] ;
			index++ ;
			if( index == 19 )
				break ;
		}while(isxdigit(pch2[index+2])) ;
		cpuserial[index] = 0 ;
	}
	printf("CPU Serial: %s\n",cpuserial) ;
	
	if(readn > 1)	{	
		pch = strstr(filebuf,"Hardware") ;
		pch2 = strstr(pch,": ") ;
		index = 0 ;
		do{
			hardware[index] = pch2[index+2] ;
			index++ ;
			if( index == 29 )
				break ;
		}while(isalnum(pch2[index+2]) || (pch2[index+2] == ' ') ) ;
		hardware[index] = 0 ;
	}
	printf("Hardware: %s\n",hardware) ;
	fclose(gci) ;
    return;
}
//==================================================================================================================================
int	MahanPI::GetIP(void)	{
	int res = 0 , index = 0 ;
	char	*str ;
	FILE *cip = NULL ;
	sprintf(buf,"ifconfig eth0 1> /root/MahanPi/tmp.txt") ;
	executecmd(buf , false) ;			//check if the IP adress is obtained
	sleep(1) ;
	if (cip == NULL) {
		sprintf(buf,"/root/MahanPi/tmp.txt") ;
		cip = fopen(buf, "r") ;
		if (cip == NULL) {
			perror("log file creation failed") ;
			exit(EXIT_FAILURE);
		}
	}
	readn = fread (buf,1,sizeof(buf),cip);
	
	if( readn > 0 )	{
		str = strstr(buf,"inet addr:") ;
		index = 10 ;
		if( str )	{
			do{
				ip[index-10] = str[index] ;
				index++ ;
				if(index > 25)			//prevent smashing!
					break ;
			}while( str[index] != ' ' ) ;
			ip[index] = 0 ;
			res = 1 ;
		}else	{		//no dhcp is released yet
			str = strstr(buf,"inet") ;
			index = 5 ;
			if( str )	{
				do{
					ip[index-5] = str[index] ;
					index++ ;
					if(index > 25)			//prevent smashing!
						break ;
				}while( str[index] != ' ' ) ;
				ip[index] = 0 ;
				res = 1 ;
			}else	{
				executecmd("service networking restart" , false) ;
			}
		}
		
		str = strstr(buf,"ether") ;
		index = 6 ;
		if( str )	{
			do{
				mac[index-6] = str[index] ;
				index++ ;
				if(index > 25)
					break ;
			}while( str[index] != ' ' ) ;
			mac[index] = 0 ;
			res = 3 ;
		}else	{ //HWaddr
			str = strstr(buf,"HWaddr") ;
			index = 7 ;
			if( str )	{
				do{
					mac[index-7] = str[index] ;
					index++ ;
					if(index > 25)
						break ;
				}while( str[index] != ' ' ) ;
				mac[index] = 0 ;
				res = 3 ;
			}
		}
	}
	
	printf("LAN IP Address:%s; , LAN MAC:%s;\n",ip,mac) ;
		
	return res ;
}
//==================================================================================================================================
void MahanPI::download_file(const char * dw_url)
{
	string dlcmd = "wget -b --limit-rate=500k --tries=100 --no-check-certificate -P /tmp/ http://";
	dlcmd += dw_url ;
	system( "rm /root/MahanPi/wget-log*" ) ;
	system( dlcmd.c_str() ) ;
	cout << "Downloading " << dlcmd << endl ;
}
//==================================================================================================================================

//==================================================================================================================================

//==================================================================================================================================
int MahanPI::init_lradc(void)	{
	const char* device = "/dev/input/event0";
	char name[256] = "Unknown";
	int	version;
	unsigned long bit[EV_MAX][NBITS(KEY_MAX)];
	
	if ((fd_key = open( device, O_RDONLY | O_NONBLOCK ) ) < 0) {
		perror("evtest");
		return -1 ;
	}
	
	if (ioctl(fd_key, EVIOCGVERSION, &version)) {
		perror("evtest: can't get version");
		return -1 ;
	}

	printf("Input driver version is %d.%d.%d\n",
		version >> 16, (version >> 8) & 0xff, version & 0xff);

	ioctl(fd_key, EVIOCGID, id);
	printf("Input device ID: bus 0x%x vendor 0x%x product 0x%x version 0x%x\n",
		id[ID_BUS], id[ID_VENDOR], id[ID_PRODUCT], id[ID_VERSION]);

	ioctl(fd_key, EVIOCGNAME(sizeof(name)), name);
	printf("Input device name: \"%s\"\n", name);
	
	memset(bit, 0, sizeof(bit));
	ioctl(fd_key , EVIOCGBIT(0, EV_MAX), bit[0]);
	
	
	return 0;
}
//==================================================================================================================================
int MahanPI::read_key(void) {
	int res = -1 ;
	struct	input_event ev;
	
	readn = read(fd_key, &ev, sizeof(struct input_event));
	if (readn < (int) sizeof(struct input_event)) {
		perror("\nevtest: error reading , no key is pressed or released !");
		return -1 ;
	}
	
	res = 0 ;
	if( (ev.value == 1) && (ev.type == 1) && (ev.code != 0) )	{
		res = ev.code ; 	//key pressed
		/*printf("Pressed Event: time %ld.%06ld, type %d , code %d , value %d\n",
				ev.time.tv_sec, ev.time.tv_usec,
				ev.type,
				ev.code,
				ev.value);*/
		
		_KeyPressedTime = ev.time.tv_sec ;
	}else if( (ev.value == 0) && (ev.type == 1) && (ev.code != 0) )	{
		/*printf("Pressed Event: time %ld.%06ld, type %d , code %d , value %d\n",
				ev.time.tv_sec, ev.time.tv_usec,
				ev.type,
				ev.code,
				0 - ev.value);*/
		res = 0 - ev.code ;		//key released
		KeyPressedTime = ev.time.tv_sec - _KeyPressedTime ;
		cout << "Key Code: " << to_string(res) << "\tKey pressed time duration is: " << to_string(KeyPressedTime) << endl ;	
	}
	
	return res ;
}
//==================================================================================================================================
void MahanPI::gpio_init(unsigned short pin_number , unsigned char gpio_mode , bool gpio_activelow)	{
	char	file_addr[128] ;
	char	str[10] ;
	int		fp , len;
	
	sprintf(file_addr,"/sys/class/gpio/unexport") ;
	fp = open(file_addr, O_WRONLY);
	len = snprintf(str, sizeof(str), "%u", pin_number) ;
	write( fp, str, len) ;
	close( fp ) ;
	
	sprintf(file_addr,"/sys/class/gpio/export") ;
	fp = open(file_addr, O_WRONLY);
	len = snprintf(str, sizeof(str), "%u", pin_number) ;
	write( fp, str, len);
	close( fp ) ;
	
	sprintf(file_addr,"/sys/class/gpio/gpio%u/direction", pin_number) ;
	fp = open(file_addr, O_WRONLY) ;
	if( gpio_mode == gpio_output )	{
		write( fp, "out", 4) ;
	}else	{
		write( fp, "in", 3) ;
	}
	close( fp ) ;

	if( gpio_mode == gpio_input)	{
		sprintf(file_addr,"/sys/class/gpio/gpio%u/edge", pin_number) ;
		fp = open(file_addr, O_WRONLY) ;
		write( fp, "falling", 7) ;
	}
	close( fp ) ;
	
	if( gpio_activelow )	{
		sprintf(file_addr,"/sys/class/gpio/gpio%u/active_low", pin_number) ;
		fp = open(file_addr, O_WRONLY) ;
		write( fp, "1", 1) ;
	}
	close( fp ) ;
}
//==================================================================================================================================
void MahanPI::gpio_write(unsigned short pin_number , unsigned char gpio_state)	{
	char	file_addr[128] ;
	int		fp ;
	
	sprintf(file_addr,"/sys/class/gpio/gpio%u/value", pin_number) ;
	fp = open( file_addr, O_WRONLY) ;
	if( gpio_state == gpio_high )	{
		write( fp, "1", 2);
	}else	{
		write( fp, "0", 2);
	}
	close( fp ) ;
}
//==================================================================================================================================
string MahanPI::GetConfigValue(const char *param )
{
	string gcv_str ;
	char rdbuf[2048] ;
	//grep "wifi_ssid" /home/mahan/media/db/azan.conf | cut -d "=" -f2
	gcv_str = "grep \"" ;
	gcv_str += param ;
	gcv_str += "\" /root/MahanPi/sip.conf | cut -d \"=\" -f2" ;
	FILE* gcv_fp = popen(gcv_str.c_str(), "r");
    if (!gcv_fp)
    {
        //std::cout << "Couldn't execute command: " << gcv_str ;
		pclose(gcv_fp) ;
        return gcv_str;
    }else{
		//std::cout << "command: " << gcv_str ;
		gcv_str = "" ;
		memset( rdbuf , 0x00 , 2048 ) ;
		while( fgets(rdbuf, 2048, gcv_fp) ) 	{
			rdbuf[strcspn(rdbuf, "\n")] = 0;
			rdbuf[strcspn(rdbuf, "\r")] = 0;
			gcv_str += rdbuf ;
			memset( rdbuf , 0x00 , 2048 ) ;
		};
		//std::cout << " ; result: " << gcv_str << std::endl;
	}
	pclose(gcv_fp) ;
	return gcv_str;
}
//==================================================================================================================================
string MahanPI::GetHardWareSetup(const char *param )
{
	string ghwsu_str ;
	char rdbuf[2048] ;
	//grep "wifi_ssid" /home/mahan/media/db/azan.conf | cut -d "=" -f2
	ghwsu_str = "grep \"" ;
	ghwsu_str += param ;
	ghwsu_str += "\" /root/MahanPi/hardware.conf | cut -d \"=\" -f2" ;
	FILE* ghwsu_fp = popen(ghwsu_str.c_str(), "r");
    if (!ghwsu_fp)
    {
        //std::cout << "Couldn't execute command: " << ghwsu_str ;
		pclose(ghwsu_fp) ;
        return ghwsu_str;
    }else{
		//std::cout << "command: " << ghwsu_str ;
		ghwsu_str = "" ;
		memset( rdbuf , 0x00 , 2048 ) ;
		while( fgets(rdbuf, 2048, ghwsu_fp) ) 	{
			rdbuf[strcspn(rdbuf, "\n")] = 0;
			rdbuf[strcspn(rdbuf, "\r")] = 0;
			ghwsu_str += rdbuf ;
			memset( rdbuf , 0x00 , 2048 ) ;
		};
		//std::cout << " ; result: " << ghwsu_str << std::endl;
	}
	pclose(ghwsu_fp) ;
	return ghwsu_str;
}
//==================================================================================================================================

//==================================================================================================================================

//==================================================================================================================================
string MahanPI::FloatTimeToString(double _time)
{
	time_t result = _time ;
	if (isnan(_time))
        return std::string();
    return std::asctime(std::localtime(&result));
}
//==================================================================================================================================
void MahanPI::Send2mplayer( const char *_cmd )	{	
	if( PIMSPlaying == true )	{
		if (mplayer_fifo_fd == -1) {
			perror("\nfifo handle is invalid or this is the first time to use fifo so try to reopen it now");
			mplayer_fifo_fd = open( "/root/MahanPi/mplayer", O_WRONLY | O_NONBLOCK) ;
			if (mplayer_fifo_fd == -1) {
				perror("\nfifo file open error ; can not write to the fifo pipe");
				return ;
			}
		}
		if (write(mplayer_fifo_fd, _cmd , strlen( _cmd )) == -1) {
			perror("\nwrite error");
			close( mplayer_fifo_fd ) ;
			mplayer_fifo_fd = -1 ;
		}
	}
}
//==================================================================================================================================
void MahanPI::Send2mpv( const char *_cmd )	{	
	message = "/bin/echo -en \"" ;
	message += _cmd ;
	message += "\" > /root/MahanPi/mpv" ;
	//cout << "Send2MPV: " << message << endl ;
	
	executecmd( message.c_str() , false ) ;
	//system( message.c_str() ) ;
	/*if( PIMSPlaying )	{
		if (mpv_fifo_fd == -1) {
			perror("\nfifo handle is invalid or this is the first time to use fifo so try to reopen it now");
			mpv_fifo_fd = open( "/root/MahanPi/mpv", O_WRONLY | O_NONBLOCK) ;
			if (mpv_fifo_fd == -1) {
				perror("\nfifo file open error ; can not write to the fifo pipe");
				return ;
			}
		}
		if (write(mpv_fifo_fd, _cmd , strlen( _cmd )) == -1) {
			perror("\nwrite error");
			close( mpv_fifo_fd ) ;
			mpv_fifo_fd = -1 ;
		}
	}*/
}
//==================================================================================================================================
void MahanPI::RemoveLastLinesFromFile( const char * fileaddr , int linecounts )
{
	message = "sed -i '$d' " ;
	message += fileaddr;
	for( int i = 0 ; i < linecounts ; i++ )	{
		executecmd( message.c_str(), false ) ;
		executecmd( "sync", false ) ;
	}
}
//==================================================================================================================================
void MahanPI::ConfigLinesFromFile( const char * fileaddr , int linecounts )
{
	
}
//==================================================================================================================================
void MahanPI::AppendToFile( const char * fileaddr , const char * linestr )
{
	std::ofstream outfile;
	outfile.open( fileaddr, std::ios_base::app); // append instead of overwrite
	outfile << linestr << endl ;
	outfile.close() ;
	executecmd( "sync", false ) ;
}
//==================================================================================================================================

//==================================================================================================================================
void MahanPI::Relay_On(void)
{
	gpio_write( Relay_GPIO , gpio_high ) ;
}
//==================================================================================================================================
void MahanPI::Relay_Off(void)
{
	gpio_write( Relay_GPIO , gpio_low ) ;
}
//==================================================================================================================================
void MahanPI::SetMasterPlayBackVolume(unsigned char _desired_volume_value)	
{
	string smpbv = "/usr/bin/amixer -c 0 set Headphone " + to_string( _desired_volume_value ) + "%" ;
	executecmd(smpbv.c_str() , false) ;
	
	smpbv = "/usr/bin/amixer -c 0 cset numid=3 2" ;
	executecmd(smpbv.c_str() , false) ;
}
//==================================================================================================================================
void MahanPI::SetMasterMicVolume(unsigned char _desired_volume_value)
{
	string smmv = "/usr/bin/amixer -c 0 set Mic1 " + to_string( _desired_volume_value ) + "%" ;
	executecmd(smmv.c_str() , false) ;
	
	smmv = "/usr/bin/amixer -c 0 cset numid=12 2" ;
	executecmd(smmv.c_str() , false) ;
}
//==================================================================================================================================

//==================================================================================================================================
void MahanPI::PlayPIMSFile( char * _file_address , unsigned char _pims_desired_volume , unsigned long _pims_desired_loop )
{
	message = "mplayer -slave -af pan=1:0.5:0.5 -channels 1 -nosub -noautosub -noframedrop -cache 512 -vc null -noborder -ao alsa:noblock:device=hw=0.0 -vo null -nolirc -input file=/root/MahanPi/mplayer  -nojoystick -noconsolecontrols -loop "+ to_string(_pims_desired_loop) + " " ;
	message += _file_address ;
	message += " -volume " ;
	message += to_string( _pims_desired_volume ) ;
	if( mplayerpipe != NULL)	{
		Send2mplayer("stop\n") ;
		pclose( mplayerpipe ) ;
		sleep(2);
		mplayerpipe = NULL ;
		//sleep(2);
		//executecmd( "killall -9 mplayer" , true ) ;
	}
	Relay_On() ;
	mplayerpipe = popen( message.c_str() , "re") ;
	if( mplayerpipe == NULL )	{
		cerr << "Unable to open the mplayer program" << endl ;
	}else	{
		PIMSPlaying = true ;
	}
}
//==================================================================================================================================

//==================================================================================================================================
void MahanPI::StopMPlayer(bool turnoff_relay)
{
	if( mplayerpipe != NULL )	{
		Send2mplayer("stop\n") ;
		sleep(1) ;
		pclose( mplayerpipe ) ;
		sleep(2);
		mplayerpipe = NULL ;
		//executecmd( "killall -9 mplayer" , true ) ;
		PIMSPlaying = false ;
	}
	if( turnoff_relay )	{
		Relay_Off() ;
	}
}
//==================================================================================================================================
void MahanPI::MPVControl(bool _command)
{
	if( _command )	{
		//PlayPIMSFolder( PIMS_ID , MasterPlayBackVolume , 0 ) ;
	}else	{
		if( mpvpipe != NULL )	{
			Send2mplayer("quit-watch-later\n") ;
			sleep(1) ;
			pclose( mpvpipe ) ;
			sleep(2);
			mpvpipe = NULL ;
			//executecmd( "killall -9 mplayer" , true ) ;
			PIMSPlaying = false ;
		}
	}
}
//==================================================================================================================================
void MahanPI::MPlayerNextTrack(void)
{
	if( mplayerpipe != NULL )
		Send2mplayer("pt_step +\n") ;
	else
		Send2mpv("playlist-next\n") ;
}
//==================================================================================================================================
void MahanPI::MPlayerPreviousTrack(void)
{
	if( mplayerpipe != NULL )	
		Send2mplayer("pt_step -\n") ;
	else
		Send2mpv("playlist-prev\n") ;
}
//==================================================================================================================================
void MahanPI::VolumeStepUP(void)
{
	if( mplayerpipe != NULL )
		Send2mplayer("volume +\n") ;
	else
		Send2mpv("add volume +3\n") ;
}
//==================================================================================================================================
void MahanPI::VolumeStepDown(void)
{
	if( mplayerpipe != NULL )
		Send2mplayer("volume -\n") ;
	else
		Send2mpv("add volume -3\n") ;
}
//==================================================================================================================================

//==================================================================================================================================

//==================================================================================================================================

//==================================================================================================================================
void MahanPI::SipRegister(void)
{
	executecmd( "cp -r /root/MahanPi/.linphonerc /root/" , false ) ;
	executecmd( "sync" , false ) ;
	if( CheckKernelProcessAlive( "linphonec" ) )	{
		executecmd( "/usr/bin/linphonecsh unregister" , false ) ;
		executecmd( "/usr/bin/linphonecsh exit" , false ) ;
		sleep(1) ;
		if( CheckKernelProcessAlive( "linphonec" ) )	{
			executecmd( "killall -9 linphonec" , false ) ;
			sleep(5) ;
		}
	}
	executecmd( "/usr/bin/linphonecsh init -c /root/.linphonerc" , false ) ;
	sleep(1) ;
	message = "/usr/bin/linphonecsh register --host " + sip_server + ":" + sip_port + " --username " + sip_user + " --password " + sip_password ;
	executecmd( message.c_str() , false ) ;
	sleep(1) ;
}
//==================================================================================================================================
void MahanPI::SipUnregister(void) 
{
	if( CheckKernelProcessAlive( "linphonec" ) )	{
		executecmd( "/usr/bin/linphonecsh unregister" , false ) ;
		executecmd( "/usr/bin/linphonecsh exit" , false ) ;
		sleep(1) ;
		if( CheckKernelProcessAlive( "linphonec" ) )	{
			executecmd( "killall -9 linphonec" , false ) ;
		}
	}
}
//==================================================================================================================================
int MahanPI::SipCheckStatus(void)
{
	int sch_res = 0 ;
	string tmp_str ;
	
	tmp_str = executecmd( "/usr/bin/linphonecsh status register" , true ) ;
	if(tmp_str.find( "registered, identity=" , 0 ) != std::string::npos )	{
		sch_res = 1 ;
	}else	{
		sch_res = -1 ;
	}
	return sch_res ;
}
//==================================================================================================================================

//==================================================================================================================================
int MahanPI::SipProcessCall(void)
{
	int spc_res = 0 ;
	string tmp_str ;
	std::string::size_type    start_position = 0;
	std::string::size_type    end_position = 0;
	
	tmp_str = executecmd( "/usr/bin/linphonecsh status hook" , true ) ;
	/*
	Incoming call from "6001" <sip:6001@172.16.0.4:8760>
	hook=answered duration=2 "6001" <sip:6001@172.16.0.4:8760>
	hook=offhook
	*/
	if( tmp_str.find( "Incoming call from" , 0 ) != std::string::npos )	{
		spc_res = 1 ;
		start_position = tmp_str.find("\"" , 0 );
		if( start_position != std::string::npos)	{
			end_position = tmp_str.find("\"" , start_position + 1 );
			if( end_position != std::string::npos)	{
				SipCallerName = tmp_str.substr(start_position + 1 , end_position - start_position - 1);
			}else	{
				SipCallerName = "" ;
			}
		}else	{
			SipCallerName = "" ;
		}
		
		start_position = tmp_str.find("<sip:" , 0 );
		if( start_position != std::string::npos)	{
			end_position = tmp_str.find("@" , start_position );
			if( end_position != std::string::npos)	{
				SipCallerID = tmp_str.substr(start_position + 5 , end_position - start_position - 5);
			}else	{
				SipCallerID = "" ;
			}
		}else	{
			SipCallerID = "" ;
		}
		
		cout << "Incoming call from " << SipCallerName << " Number: " << SipCallerID << endl ;
	}else if( tmp_str.find( "hook=answered" , 0 ) != std::string::npos )	{
		spc_res = 2 ;
	}else if( tmp_str.find( "hook=offhook" , 0 ) != std::string::npos ) 	{
		spc_res = 0 ;
	}
	
	
	return spc_res ;
}
//==================================================================================================================================
bool MahanPI::CheckKernelProcessAlive( const char * _processname )
{
	bool ckp_res ;
	message = "pidof " ;
	message += _processname ;
	
	if( executecmd( message.c_str() , true ).empty() )
		ckp_res = false ;
	else
		ckp_res = true ;
	
	return ckp_res ;
}
//==================================================================================================================================
int MahanPI::SipAnswerCall(void)
{
	int sac_res = -1 ;
	string tmp_str ;
	size_t current = 0, previous = 0 ;
	
	AllowedNumbers.clear() ;
	tmp_str = GetConfigValue( "sip_allowed_numbers" ) ;
	current = tmp_str.find_first_of(",");
	if( current != std::string::npos )	{
		while (current != std::string::npos) {
			AllowedNumbers.push_back(tmp_str.substr(previous, current - previous));
			previous = current + 1;
			current = tmp_str.find_first_of(",", previous);
		}
		if( current != std::string::npos )
			AllowedNumbers.push_back(tmp_str.substr(previous, current - previous));
	}
	
	if( AllowedNumbers.size() > 0 )	{
		if( AllowedNumbers[0].find( "allow_all" , 0 ) != std::string::npos )	{
			sleep( 3 ) ;
			executecmd( "/usr/bin/linphonecsh generic answer" , false ) ;
			SIP_Hook_On = true ;
			sac_res = 0 ;
			return sac_res ;
		}
	}
		
	for( int i = 0 ; i < AllowedNumbers.size() ; i++)	{
		if( AllowedNumbers[i].find( SipCallerID.c_str() , 0 ) != std::string::npos )	{
			sleep( 3 ) ;
			executecmd( "/usr/bin/linphonecsh generic answer" , false ) ;
			SIP_Hook_On = true ;
			sac_res = i ;
			break ;
		}
	}
	
	if( sac_res == -1 )	{
		executecmd( "/usr/bin/linphonecsh generic terminate" , false ) ;
		SIP_Hook_On = false ;
		sac_res = -1 ;
	}
	
	return sac_res ;
}
//==================================================================================================================================
void MahanPI::SipTerminateCall(void)
{
	executecmd( "/usr/bin/linphonecsh generic terminate" , false ) ;
	SIP_Hook_On = false ;
}
//==================================================================================================================================

//==================================================================================================================================

//==================================================================================================================================

//==================================================================================================================================

//==================================================================================================================================