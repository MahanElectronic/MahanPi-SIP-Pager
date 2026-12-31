#include <QtWidgets>
#include <QString>
#include <QLabel>
#include <QFontDatabase>
//==================================================================================================================================
using namespace std;

#include "functions.h"
#include "main.h"
//==================================================================================================================================
const char* cur_version = "1400_10_1_0_01" ;

//==================================================================================================================================
int main(int argc, char *argv[])
{
    int SipStatus = 0  , SipCalls = 0 ;	
	
	signal(SIGINT , sigint);
	signal( SIGTERM, sigterm );
		
	MahanPI mahanpi;
	mahanpi.init() ;
	
	mahanpi.JalaliCal() ;	
		
	QApplication app(argc, argv);
	QFontDatabase fontDB ;
	fontDB.removeAllApplicationFonts() ;
	qDebug() << "All Font successfully removed" ;
	fontDB.addApplicationFont( "/root/MahanPi/IRANSans.ttf" ) ;
	qDebug() << "Font successfully added" ;
    QWidget window ;
	window.setFixedWidth(480) ;
	window.setFixedHeight(272) ;
	//window.move(0, 0) ;
    //window.resize(480, 136);
    window.setWindowTitle(QApplication::translate("childwidget", "Child widget"));
    window.setLayoutDirection(Qt::RightToLeft) ;
	
	QLabel *Date = new QLabel("Date" , &window);
	QLabel *Clock = new QLabel("Clock" , &window);
	QLabel *Week_Day = new QLabel("Week_Day" , &window);
	QLabel *IPLabel = new QLabel("IP" , &window);
	QLabel *UPTime = new QLabel("UPTime" , &window);
	QLabel *SIPStatusLabel = new QLabel("SIPStatusLabel" , &window);
	QLabel *MenuKeyLeft = new QLabel("MenuKeyLeft" , &window);
	QLabel *MenuKeyMidLeft = new QLabel("MenuKeyMidLeft" , &window);
	QLabel *MenuKeyRight = new QLabel("MenuKeyLeft" , &window);	
	QLabel *MenuKeyMidRight = new QLabel("MenuKeyLeft" , &window);	
	
	
	Date->setGeometry(0, 0, 270, 30);
	mahanpi.message = "تاریخ: ";
	mahanpi.message += to_string(mahanpi.jal_year) + "/" + to_string(mahanpi.jal_mon) + "/" + to_string(mahanpi.jal_day) ;
	Date->setText( mahanpi.message.c_str() );
	Date->setAlignment(Qt::AlignLeft);
	Date->setAutoFillBackground(false);
	Date->setAttribute(Qt::WA_TranslucentBackground);
	Date->setStyleSheet("color : white;\
						background-color: rgba(0,0,0,0);\
						background: transparent;\
						font-family: \"IRANSans\";") ;
	Date->setFixedSize(270, 30);
	
	Clock->setGeometry(270, 0, 210, 30);
    strftime(mahanpi.buf,60,"%I:%M%p",mahanpi.timeinfo);
	mahanpi.message = "ساعت: ";
	mahanpi.message += mahanpi.buf ;
	Clock->setText( mahanpi.message.c_str() );
	Clock->setAlignment(Qt::AlignLeft);
	Clock->setAutoFillBackground(false);
	Clock->setAttribute(Qt::WA_TranslucentBackground);
	Clock->setStyleSheet("color : white;\
						background-color: rgba(0,0,0,0);\
						background: transparent;\
						font-family: \"IRANSans\";") ;
	Clock->setFixedSize(210, 30);
	
	Week_Day->setGeometry(270, 30, 210, 30);
	mahanpi.message = "روز هفته: ";
	mahanpi.message += mahanpi.GetDayOfWeek() ;
	Week_Day->setText( mahanpi.message.c_str() );
	Week_Day->setAlignment(Qt::AlignLeft);
	Week_Day->setAutoFillBackground(false);
	Week_Day->setAttribute(Qt::WA_TranslucentBackground);
	Week_Day->setStyleSheet("color : white;\
						background-color: rgba(0,0,0,0);\
						background: transparent;\
						font-family: \"IRANSans\";") ;
	Clock->setFixedSize(210, 30);
	
	IPLabel->setGeometry(0, 30, 270, 30);
	mahanpi.message = "آی پی اتصال شبکه: "  ;
	mahanpi.message += mahanpi.ip ;
	IPLabel->setText( mahanpi.message.c_str() );
	IPLabel->setAlignment(Qt::AlignLeft);
	IPLabel->setAutoFillBackground(false);
	IPLabel->setAttribute(Qt::WA_TranslucentBackground);
	IPLabel->setStyleSheet("color : white;\
						background-color: rgba(0,0,0,0);\
						background: transparent;\
						font-family: \"IRANSans\";") ;
	IPLabel->setFixedSize(270, 30);
	
	UPTime->setGeometry(0, 60, 480, 30);
	mahanpi.message = "System UP time: Just powered on , less than 1 minute"  ;
	UPTime->setText( mahanpi.message.c_str() );
	UPTime->setAlignment(Qt::AlignLeft);
	UPTime->setAutoFillBackground(false);
	UPTime->setAttribute(Qt::WA_TranslucentBackground);
	UPTime->setStyleSheet("color : red;\
						background-color: rgba(0,0,0,0);\
						background: transparent;\
						font-family: \"IRANSans\";") ;
	UPTime->setFixedSize(480, 30);
	
	SIPStatusLabel->setGeometry(0, 90, 480, 60);
	mahanpi.message = "وضعیت تلفن: در حال رجیستر کردن"  ;
	SIPStatusLabel->setText( mahanpi.message.c_str() );
	SIPStatusLabel->setAlignment(Qt::AlignLeft);
	SIPStatusLabel->setAutoFillBackground(false);
	SIPStatusLabel->setAttribute(Qt::WA_TranslucentBackground);
	SIPStatusLabel->setStyleSheet("color : white;\
						background-color: rgba(0,0,0,0);\
						background: transparent;\
						font-family: \"IRANSans\";") ;
	SIPStatusLabel->setFixedSize(480, 60);
	
	
	MenuKeyLeft->setGeometry(0, 242, 120, 30);
	mahanpi.message = "ریبوت"  ;
	MenuKeyLeft->setText( mahanpi.message.c_str() );
	MenuKeyLeft->setAlignment(Qt::AlignCenter);
	MenuKeyLeft->setAutoFillBackground(false);
	MenuKeyLeft->setAttribute(Qt::WA_TranslucentBackground);
	MenuKeyLeft->setStyleSheet("color : #c3e809;\
						background-color: rgba(0,0,0,0);\
						background: transparent;\
						font-family: \"IRANSans\";") ;
	MenuKeyLeft->setFixedSize(120, 30);
	
	
	
	MenuKeyMidLeft->setGeometry(120, 242, 120, 30);
	mahanpi.message = "خاموش"  ;
	MenuKeyMidLeft->setText( mahanpi.message.c_str() );
	MenuKeyMidLeft->setAlignment(Qt::AlignCenter);
	MenuKeyMidLeft->setAutoFillBackground(false);
	MenuKeyMidLeft->setAttribute(Qt::WA_TranslucentBackground);
	MenuKeyMidLeft->setStyleSheet("color : #c3e809;\
						background-color: rgba(0,0,0,0);\
						background: transparent;\
						font-family: \"IRANSans\";") ;
	MenuKeyMidLeft->setFixedSize(120, 30);
	
	
	MenuKeyRight->setGeometry(240, 242, 120, 30);
	mahanpi.message = "آلارم"  ;
	MenuKeyRight->setText( mahanpi.message.c_str() );
	MenuKeyRight->setAlignment(Qt::AlignCenter);
	MenuKeyRight->setAutoFillBackground(false);
	MenuKeyRight->setAttribute(Qt::WA_TranslucentBackground);
	MenuKeyRight->setStyleSheet("color : #c3e809;\
						background-color: rgba(0,0,0,0);\
						background: transparent;\
						font-family: \"IRANSans\";") ;
	MenuKeyRight->setFixedSize(120, 30);
	
	
	MenuKeyMidRight->setGeometry(360, 242, 120, 30);
	mahanpi.message = "گزارشات"  ;
	MenuKeyMidRight->setText( mahanpi.message.c_str() );
	MenuKeyMidRight->setAlignment(Qt::AlignCenter);
	MenuKeyMidRight->setAutoFillBackground(false);
	MenuKeyMidRight->setAttribute(Qt::WA_TranslucentBackground);
	MenuKeyMidRight->setStyleSheet("color : #c3e809;\
						background-color: rgba(0,0,0,0);\
						background: transparent;\
						font-family: \"IRANSans\";") ;
	MenuKeyMidRight->setFixedSize(120, 30);
	
	
	window.setStyleSheet("font-family: \"IRANSans\";\
						background-image:url(\"bkgnd.jpg\"); background-position: center;" );
    window.show();
    app.processEvents();
	
	mahanpi.SipRegister() ;
	
	while( mahanpi.ThreadContinue ) {
		mahanpi.JalaliCal() ;
		if( (mahanpi.timeinfo->tm_hour == 0) )	{
			if( (mahanpi.timeinfo->tm_min == 0) && (mahanpi.timeinfo->tm_sec == 0) )	{
				mahanpi.message = "تاریخ: ";
				mahanpi.message += to_string(mahanpi.jal_year) + "/" + to_string(mahanpi.jal_mon) + "/" + to_string(mahanpi.jal_day) ;
				Date->setText( mahanpi.message.c_str() );
				
				mahanpi.message = "روز هفته: ";
				mahanpi.message += mahanpi.GetDayOfWeek() ;
				Week_Day->setText( mahanpi.message.c_str() );
				
				mahanpi.GetIP() ;
				mahanpi.message = "آی پی اتصال شبکه: "  ;
				mahanpi.message += mahanpi.ip ;
				IPLabel->setText( mahanpi.message.c_str() );
				
				mahanpi.FirstRun = true ;		// new day starts !
			}
		}
		
		strftime(mahanpi.buf,60,"%I:%M:%S%p",mahanpi.timeinfo);
		mahanpi.message = "ساعت: ";
		mahanpi.message += mahanpi.buf ;
		Clock->setText( mahanpi.message.c_str() );
		
						
		mahanpi.KeyPressed = mahanpi.read_key() ;
		if( mahanpi.KeyPressed > 0 )	{
			//Menu
			cout << "New Key Pressed: Code= " << to_string(mahanpi.KeyPressed) << endl ;
			switch( mahanpi.KeyPressed )	{
				//Left
				case 103 :			//KEY_UP
					mahanpi.executecmd( "reboot" , false ) ;
					break ;
				//Mid Left
				case 105 :			//KEY_LEFT
					mahanpi.executecmd( "poweroff" , false ) ;
					break ;
				//Mid Right
				case 114 :			//KEY_VOLUMEDOWNKEY_UP
					if( !mahanpi.PIMSPlaying )
						mahanpi.PlayPIMSFile( "/root/MahanPi/alarm.mp3" , mahanpi.MasterPlayBackVolume , 0 ) ;
					else
						mahanpi.StopMPlayer( true ) ;
					break ;
				//right
				case 106 :			//KEY_RIGHTKEY_UP
					
					break ;
				case 28 :			//KEY_ENTER
					
					break ;
				case 1 :			//KEY_ESC
					
					break ;
				case 2 :			//KEY_1
					
					break ;
				case 3 :			//KEY_2
					
					break ;
				case 4 :			//KEY_3
					
					break ;
				case 14 :			//KEY_BACKSPACE
				
				default :
				
					break;
			}
		}
		if( mahanpi.timeinfo->tm_sec == 0 )
			UPTime->setText( mahanpi.executecmd( "uptime -p", true ).c_str() ) ;
		
		SipStatus = mahanpi.SipCheckStatus() ;
		if( SipStatus >= 0 )	{
			SipCalls = mahanpi.SipProcessCall() ;
			if( SipCalls == 1 )	{	//active incoming callo
				mahanpi.message = "وضعیت تلفن: تماس ورودی از شماره "  ;
				mahanpi.message += mahanpi.SipCallerID ;
					mahanpi.message += " نام دفتر تلفن: " ;
					mahanpi.message += mahanpi.SipCallerName ;
				SIPStatusLabel->setText( mahanpi.message.c_str() ) ;
				app.processEvents();
				if( mahanpi.SipAnswerCall() >= 0 )	{
					mahanpi.message = "وضعیت تلفن: تماس فعال با شماره "  ;
					mahanpi.message += mahanpi.SipCallerID ;
					mahanpi.message += " نام دفتر تلفن: " ;
					mahanpi.message += mahanpi.SipCallerName ;
					SIPStatusLabel->setText( mahanpi.message.c_str() ) ;
					AcceptedCallsCount++ ;
				}else{
					mahanpi.message = "وضعیت تلفن: رد تماس از شماره غیر مجاز "  ;
					mahanpi.message += mahanpi.SipCallerID ;
					mahanpi.message += " نام دفتر تلفن: " ;
					mahanpi.message += mahanpi.SipCallerName ;
					SIPStatusLabel->setText( mahanpi.message.c_str() ) ;
					RejectedCallsCount++ ;
				}
				app.processEvents();
				sleep( 3 ) ;
			}else if( SipCalls == 0 )	{
				if( mahanpi.SIP_Hook_On )	{
					mahanpi.SipTerminateCall() ;
				}
						
				mahanpi.message = "وضعیت تلفن: registered شماره داخلی پیجر: "  ;
				mahanpi.message += 	mahanpi.sip_user ;
				mahanpi.message += "\n" ;
				mahanpi.message += "تماس های موفق: " + to_string( AcceptedCallsCount ) + "\t\t" ;
				mahanpi.message += "تماس های رد شده: " + to_string( RejectedCallsCount ) ;
				SIPStatusLabel->setText( mahanpi.message.c_str() ) ;
			}else if( SipCalls == 2 )	{
				
			}
		}else	{
			mahanpi.message = "وضعیت تلفن: در حال رجیستر کردن"  ;
			SIPStatusLabel->setText( mahanpi.message.c_str() ) ;
			mahanpi.SipUnregister() ;
			mahanpi.SipRegister() ;
		}
		
		app.processEvents();
		usleep(10000) ;
		
		if( ExitSignal == true )
			mahanpi.ThreadContinue = false ;
	}
	
	mahanpi.SipUnregister() ;
	cin.ignore();
	app.quit();	
	exit(0) ;
}
//==================================================================================================================================