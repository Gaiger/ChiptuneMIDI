#ifdef _MSC_VER
#define _CRT_SECURE_NO_WARNINGS
#endif

#include <QtGlobal>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

#include <stdio.h>
#include <QApplication>
#include <QDebug>
#include <QThread>

#include "TuneManager.h"
#include "ChiptuneMidiSynthesizerWidget.h"

/**********************************************************************************/

int main(int argc, char* argv[])
{
#if(1)
#ifdef Q_OS_WIN
	if (AttachConsole(ATTACH_PARENT_PROCESS) /*|| AllocConsole()*/){
		freopen("CONOUT$", "w", stdout);
		freopen("CONOUT$", "w", stderr);
		freopen("CONIN$", "r", stdin);
	}
	setvbuf(stdout, NULL, _IONBF, 0);
#endif
#endif
#ifdef Q_OS_WIN
	_putenv("QT_SCALE_FACTOR=1");
	_putenv("QT_AUTO_SCREEN_SCALE_FACTOR=0");
#endif
	QApplication app(argc, argv);
	qInfo() << "ChiptuneMIDI engine version ="
			<< qPrintable(TuneManager::GetChiptuneEngineVersionString());

	int sampling_rate = 44100;
#ifdef _DEBUG
	sampling_rate = 16000;
#endif
	TuneManager *p_tune_manager = new TuneManager(true, sampling_rate, 16);
	QObject::connect(&app, &QCoreApplication::aboutToQuit,
					   p_tune_manager, &QObject::deleteLater, Qt::BlockingQueuedConnection);

	QThread *p_tune_manager_working_thread = new QThread();
	QObject::connect(p_tune_manager, &QObject::destroyed,
					 p_tune_manager_working_thread, &QThread::quit, Qt::DirectConnection);
	QObject::connect(p_tune_manager_working_thread, &QThread::finished,
					 p_tune_manager_working_thread, &QObject::deleteLater);
	p_tune_manager->QObject::moveToThread(p_tune_manager_working_thread);
	p_tune_manager_working_thread->QThread::start(QThread::HighPriority);

	ChiptuneMidiSynthesizerWidget chiptune_midi_synthesizer_widget(p_tune_manager);
	chiptune_midi_synthesizer_widget.show();
	chiptune_midi_synthesizer_widget.setFocus();
	int const ret = app.exec();

	p_tune_manager_working_thread->wait();
	return ret;
}
