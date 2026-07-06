#include <QDebug>

#include <QThread>
#include <QGridLayout>
#include <QElapsedTimer>
#include <QDateTime>
#include <QMimeData>
#include <QFile>
#include <QFileDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QMap>

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
#ifdef Q_OS_WIN
#include <QWinTaskbarButton>
#include <QWinTaskbarProgress>
#endif
#endif

#include "chiptune_midi_define.h"

#include "ui_ChiptuneMidiPlayerWidgetForm.h"

#include "ChiptuneMidiValues.h"
#include "InstrumentTimbreIniFile.h"

#include "MidSongManager.h"
#include "ProgressSlider.h"

#include "WaveChartView.h"
#include "PlayerSequencerWidget.h"
#include "ChannelListWidget.h"
#include "PlayerChannelNodeWidget.h"

#include "ChiptuneMidiPlayerWidget.h"

typedef struct
{
	char chunk_id[4];							// RIFF string
	unsigned int chunk_size;					// overall size of file in bytes
	char format[4];								// WAVE string
	char subchunk1_id[4];						// fmt string with trailing null char
	unsigned int subchunk1_size;				// length of the format data as listed above
	unsigned short audio_format;					// format type. 1-PCM, 3- IEEE float, 6 - 8bit A law, 7 - 8bit mu law
	unsigned short number_of_channels;			// no.of channels
	unsigned int sampling_rate;					// sampling rate (blocks per second)
	unsigned int byte_rate;						// SampleRate * NumChannels * BitsPerSample/8
	unsigned short block_align;					// NumChannels * BitsPerSample/8
	unsigned short bits_per_sample;				// bits per sample, 8- 8bits, 16- 16 bits etc
	char subchunk2_id[4];						// DATA string or FLLR string
	unsigned int subchunk2_size;				// NumSamples * NumChannels * BitsPerSample/8 - size of the next chunk that will be read
} wav_header_t;

#define WAV_HEADER_SIZE							(sizeof(wav_header_t))

/**********************************************************************************/
void fill_wav_header(unsigned int const number_of_channels, unsigned int const sampling_rate,
					 unsigned int const bits_per_sample, unsigned int const wave_data_size_in_bytes,
						  unsigned char const wav_header_array[WAV_HEADER_SIZE])
{
	wav_header_t *p_wav_header = (wav_header_t*)wav_header_array;
	p_wav_header->chunk_id[0] = 'R';
	p_wav_header->chunk_id[1] = 'I';
	p_wav_header->chunk_id[2] = 'F';
	p_wav_header->chunk_id[3] = 'F';

	p_wav_header->format[0] = 'W';
	p_wav_header->format[1] = 'A';
	p_wav_header->format[2] = 'V';
	p_wav_header->format[3] = 'E';

	p_wav_header->subchunk1_id[0] = 'f';
	p_wav_header->subchunk1_id[1] = 'm';
	p_wav_header->subchunk1_id[2] = 't';
	p_wav_header->subchunk1_id[3] = ' ';

	p_wav_header->subchunk2_id[0] = 'd';
	p_wav_header->subchunk2_id[1] = 'a';
	p_wav_header->subchunk2_id[2] = 't';
	p_wav_header->subchunk2_id[3] = 'a';

	p_wav_header->subchunk1_size = 16;
	p_wav_header->audio_format = 1;
	p_wav_header->number_of_channels = number_of_channels;
	p_wav_header->sampling_rate = sampling_rate;
	p_wav_header->byte_rate = number_of_channels * sampling_rate * bits_per_sample / 8;
	p_wav_header->block_align = number_of_channels * bits_per_sample / 8;
	p_wav_header->bits_per_sample = bits_per_sample;

	p_wav_header->subchunk2_size = wave_data_size_in_bytes;
	p_wav_header->chunk_size = wave_data_size_in_bytes + (WAV_HEADER_SIZE - 8);
	return ;
}

/**********************************************************************************/

int SaveAsWavFile(TuneManager * p_tune_manager, QString filename)
{
	if(false == filename.endsWith(".wav", Qt::CaseInsensitive)){
		filename.append(".wav");
	}
	qDebug() << "saving as wav file " << filename;

	QElapsedTimer elasped_timer;
	elasped_timer.start();
	p_tune_manager->SetStartTimeInSeconds(0);
	int data_buffer_size = p_tune_manager->GetNumberOfChannels()
			* p_tune_manager->GetSamplingRate() * p_tune_manager->GetSamplingSize()/8;
	QByteArray wave_bytearray;
	while(1)
	{
		wave_bytearray += p_tune_manager->TakeWave(data_buffer_size);
		if(true == p_tune_manager->IsTuneEnding()){
			break;
		}
	}
	qDebug() << "Generate wave data elpased" << elasped_timer.elapsed() << "ms";
	unsigned char wav_header[WAV_HEADER_SIZE];
	fill_wav_header(p_tune_manager->GetNumberOfChannels(), p_tune_manager->GetSamplingRate(),
				p_tune_manager->GetSamplingSize(), wave_bytearray.size(), &wav_header[0]);

	QFile file(filename);
	if(false == file.open(QIODevice::ReadWrite | QIODevice::Truncate)){
		qDebug() << "open file fail";
		return -2;
	}

	int file_size = file.write(QByteArray((char*)&wav_header, WAV_HEADER_SIZE) + wave_bytearray);
	file.close();

	qDebug() << "file saved, size = " << file_size << " bytes";
	return 0;
}

/**********************************************************************************/

class SaveAsWavFileThread: public QThread {
public :
	SaveAsWavFileThread(TuneManager *p_tune_manager, QString filename)
		: m_p_tune_manager(p_tune_manager), m_filename(filename){}
protected:
	void run(void) Q_DECL_OVERRIDE { SaveAsWavFile(m_p_tune_manager, m_filename); }
private:
	TuneManager * const m_p_tune_manager;
	QString const m_filename;
};

/**********************************************************************************/

void FillWidget(QWidget *p_widget, QWidget *p_filled_widget)
{
	QGridLayout *p_layout = nullptr;
	do
	{
		p_layout = (QGridLayout*)p_filled_widget->layout();
		if(nullptr != p_layout){
			break;
		}
		p_layout = new QGridLayout(p_filled_widget);
		p_layout->setContentsMargins(0, 0, 0, 0);
		p_layout->setSpacing(0);
	} while(0);
	p_layout->addWidget(p_widget, 0, 0);
}

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
/**********************************************************************************/

void SetFontSizeForWidgetSubtree(QWidget * const p_root_widget, int const target_point_size,
								 bool const is_to_set_only_if_point_size_matches_root)
{
	int const original_font_point_size = p_root_widget->QWidget::font().pointSize();

	{
		QFont font = p_root_widget->QWidget::font();
		font.setPointSize(target_point_size);
	}
	QList<QWidget*> widget_pointer_list = p_root_widget->QObject::findChildren<QWidget*>();
	QListIterator<QWidget*> widget_pointer_iterator(widget_pointer_list);
	while(widget_pointer_iterator.hasNext())
	{
		QWidget *p_widget = widget_pointer_iterator.next();

		bool is_to_set = true;
		do
		{
			if(false == is_to_set_only_if_point_size_matches_root){
				break;
			}
			if(p_widget->QWidget::font().pointSize() != original_font_point_size){
				is_to_set = false;
			}
		} while (0);
		if(true == is_to_set){
			QFont font = p_widget->QWidget::font();
			font.setPointSize(target_point_size);
			p_widget->QWidget::setFont(font);
		}
	}
}
#endif

/**********************************************************************************/
#define INSTRUMENT_TIMBRES_INI_FILE_NAME_STRING	QStringLiteral("instrument_timbres.ini")


#define PLAYBACK_TICK_INQUIRY_INTERVAL_IN_MILLISECONDS 		(35)

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
	#define AUDIO_BUFFER_TIME_FACTOR    					(2)
#else
	#define AUDIO_BUFFER_TIME_FACTOR    					(6)
#endif

#define AUDIO_PLAYER_BUFFER_IN_MILLISECONDS						\
	(AUDIO_BUFFER_TIME_FACTOR * PLAYBACK_TICK_INQUIRY_INTERVAL_IN_MILLISECONDS)

ChiptuneMidiPlayerWidget::ChiptuneMidiPlayerWidget(TuneManager * p_tune_manager, QWidget *parent)
	: QWidget(parent),
	m_p_tune_manager(p_tune_manager),
	m_p_mid_song_manager(nullptr),

	m_playback_state_inquiry_timer_id(-1),
	m_playback_tick_inquiry_timer_id(-1),
	m_audio_player_buffer_in_milliseconds(AUDIO_PLAYER_BUFFER_IN_MILLISECONDS),
	m_p_sequencer_widget(nullptr),
	ui(new Ui::ChiptuneMidiPlayerWidget)
{
	ui->setupUi(this);

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
	SetFontSizeForWidgetSubtree(this, QWidget::font().pointSize() + 2, true);
#endif
	{
		QFont font20("Monospace");
		font20.setStyleHint(QFont::TypeWriter);
		font20.setPixelSize(20);
		ui->PlayPositionLabel->setFont(font20);

		font20 = ui->MessageLabel->font();
		font20.setStyleHint(QFont::SansSerif);
		font20.setPixelSize(20);
		ui->MessageLabel->setFont(font20);
	}

	do {
		m_p_wave_chartview = new WaveChartView(
					p_tune_manager->GetNumberOfChannels(),
					p_tune_manager->GetSamplingRate(), p_tune_manager->GetSamplingSize(), this);
		FillWidget(m_p_wave_chartview, ui->WaveWidget);
		QObject::connect(p_tune_manager, &TuneManager::WaveDelivered,
						 m_p_wave_chartview, &WaveChartView::UpdateWave, Qt::QueuedConnection);
	} while(0);

	m_p_audio_player = new AudioPlayer(m_p_tune_manager->GetNumberOfChannels(),
									   m_p_tune_manager->GetSamplingRate(),
									   m_p_tune_manager->GetSamplingSize(),
									   m_audio_player_buffer_in_milliseconds, nullptr);
	QObject::connect(p_tune_manager, &TuneManager::WaveDelivered,
					 m_p_audio_player, &AudioPlayer::FeedData, Qt::DirectConnection);
	QObject::connect(m_p_audio_player, &AudioPlayer::DataRequested,
					 p_tune_manager, &TuneManager::RequestWave, Qt::DirectConnection);

	QThread *p_audio_player_working_thread = new QThread();
	QObject::connect(m_p_audio_player, &QObject::destroyed,
					 p_audio_player_working_thread, &QThread::quit, Qt::DirectConnection);
	QObject::connect(p_audio_player_working_thread, &QThread::finished,
					 p_audio_player_working_thread, &QThread::deleteLater);
	m_p_audio_player->QObject::moveToThread(p_audio_player_working_thread);
	p_audio_player_working_thread->QThread::start(QThread::NormalPriority);

	QObject::connect(ui->PlayProgressSlider, &ProgressSlider::MousePressed, this,
						 &ChiptuneMidiPlayerWidget::HandlePlayProgressSliderMousePressed);
	QObject::connect(m_p_audio_player, &AudioPlayer::StateChanged,
					 this, &ChiptuneMidiPlayerWidget::HandleAudioPlayerStateChanged, Qt::QueuedConnection);

	ui->OpenMidiFilePushButton->setToolTip(tr("Open MIDI File"));
	ui->SaveWavFilePushButton->setToolTip(tr("Save as .wav file"));
	ui->LoadTimbresPushButton->setToolTip(tr("Load instrument timbre parameters from %1")
										  .arg(INSTRUMENT_TIMBRES_INI_FILE_NAME_STRING));
	ui->StoreTimbresPushButton->setToolTip(tr("Store instrument timbre parameters for output-enabled channels to %1")
										   .arg(INSTRUMENT_TIMBRES_INI_FILE_NAME_STRING));

	ui->PitchShiftSpinBox->setToolTip(tr("Shift the pitch in the unit of semitone"));
	QLineEdit *p_lineEdit = ui->PitchShiftSpinBox->findChild<QLineEdit *>();
	p_lineEdit->setReadOnly(true);

	QWidget::setFocusPolicy(Qt::StrongFocus);
	QWidget::setFixedSize(QWidget::size());
	QWidget::setAcceptDrops(true);

	qApp->installEventFilter(this);
	EjectMidiFile();
	ui->StoreTimbresPushButton->setEnabled(false);
}

/**********************************************************************************/

ChiptuneMidiPlayerWidget::~ChiptuneMidiPlayerWidget()
{
	do
	{
		if(nullptr == m_p_audio_player){
			break;
		}
		m_p_audio_player->Stop();
		if (m_p_audio_player->QObject::thread() == QThread::currentThread()){
			delete m_p_audio_player;
			break;
		}
		m_p_audio_player->QObject::deleteLater();
	}while(0);
	m_p_audio_player = nullptr;
	if(nullptr != m_p_mid_song_manager){
		delete m_p_mid_song_manager;
		m_p_mid_song_manager = nullptr;
	}
}

static QString FormatTimeString(qint64 timeMilliSeconds)
{
	qint64 seconds = timeMilliSeconds / 1000;
	const qint64 minutes = seconds / 60;
	seconds -= minutes * 60;
	return QStringLiteral("%1:%2")
		.arg(minutes, 2, 10, QLatin1Char('0'))
		.arg(seconds, 2, 10, QLatin1Char('0'));
}

/**********************************************************************************/

int ChiptuneMidiPlayerWidget::LoadAndPlayMidiFile(QString filename_string)
{
	EjectMidiFile();

	QThread::msleep(10);
	QString message_string;
	m_opened_file_info = QFileInfo(filename_string);
	int ret = 0;
	do {
		MidSongManager *p_mid_song_manager = MidSongManager::Create(filename_string);
		if(nullptr == p_mid_song_manager){
			message_string = QString::asprintf("Not a MIDI File");
			ui->MessageLabel->setText(message_string);
			ret = -1;
			break;
		}
		m_p_mid_song_manager = p_mid_song_manager;
		m_p_tune_manager->SetMidiMessageProvider(m_p_mid_song_manager);

		ChannelListWidget * const p_channel_list_widget = new ChannelListWidget(ui->TimbreListWidget);
		QObject::connect(p_channel_list_widget, &ChannelListWidget::OutputEnabled,
						 this, &ChiptuneMidiPlayerWidget::HandleChannelOutputEnabled);
		QObject::connect(p_channel_list_widget, &ChannelListWidget::MelodicChannelTimbreChanged,
						 this, &ChiptuneMidiPlayerWidget::HandleMelodicChannelTimbreChanged);
		FillWidget(p_channel_list_widget, ui->TimbreListWidget);

		instrument_timbre_t const default_instrument_timbre = GetDefaultInstrumentTimbre();

		int channel_number = m_p_tune_manager->GetChannelInstrumentPairList().size();
		for(int i = 0; i < channel_number; i++){
			int channel_index = m_p_tune_manager->GetChannelInstrumentPairList().at(i).first;
			int instrument_code = m_p_tune_manager->GetChannelInstrumentPairList().at(i).second;
			PlayerChannelNodeWidget * const p_channel_node_widget =
					new PlayerChannelNodeWidget(channel_index, instrument_code, p_channel_list_widget);
			p_channel_list_widget->AddChannelNode(channel_index, p_channel_node_widget);

			if(MIDI_PERCUSSION_CHANNEL == channel_index){
				continue;
			}
			p_channel_list_widget->SetMelodicChannelTimbre(channel_index,
														   default_instrument_timbre.waveform,
														   default_instrument_timbre.envelope_attack_curve,
														   default_instrument_timbre.envelope_attack_duration_in_seconds,
														   default_instrument_timbre.envelope_decay_curve,
														   default_instrument_timbre.envelope_decay_duration_in_seconds,
														   default_instrument_timbre.envelope_note_on_sustain_level,
														   default_instrument_timbre.envelope_release_curve,
														   default_instrument_timbre.envelope_release_duration_in_seconds,
														   default_instrument_timbre.envelope_note_off_hold_sustain_level,
														   default_instrument_timbre.envelope_note_off_hold_sustain_curve,
														   default_instrument_timbre.envelope_note_off_hold_sustain_duration_in_seconds,
														   false);
			m_p_tune_manager->SetMelodicChannelTimbre((int8_t)channel_index, default_instrument_timbre.waveform,
													default_instrument_timbre.envelope_attack_curve,
													default_instrument_timbre.envelope_attack_duration_in_seconds,
													default_instrument_timbre.envelope_decay_curve,
													default_instrument_timbre.envelope_decay_duration_in_seconds,
													default_instrument_timbre.envelope_note_on_sustain_level,
													default_instrument_timbre.envelope_release_curve,
													default_instrument_timbre.envelope_release_duration_in_seconds,
													default_instrument_timbre.envelope_note_off_hold_sustain_level,
													default_instrument_timbre.envelope_note_off_hold_sustain_curve,
													default_instrument_timbre.envelope_note_off_hold_sustain_duration_in_seconds);
		}

		if(true == ui->LoadTimbresPushButton->isChecked()){
			int const load_timbres_ret = LoadAndApplyTimbres();
			if(-1 == load_timbres_ret){
				ui->LoadTimbresPushButton->setChecked(false);
				QMessageBox::warning(this, QStringLiteral("Load Timbres"),
									 tr("%1 not found.").arg(INSTRUMENT_TIMBRES_INI_FILE_NAME_STRING));
			}
		}
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
		SetFontSizeForWidgetSubtree(p_channel_list_widget,
										p_channel_list_widget->QWidget::font().pointSize() + 3, false);
#endif
		m_p_sequencer_widget = new PlayerSequencerWidget(m_p_mid_song_manager, m_p_tune_manager,
											   m_audio_player_buffer_in_milliseconds/1000.0,
											   ui->SequencerScrollArea);

		m_midi_file_duration_in_milliseconds = (int)(1000 * p_mid_song_manager->GetMidiFileDurationInSeconds());
		m_midi_file_duration_time_string = FormatTimeString(m_midi_file_duration_in_milliseconds);
		ui->PlayPositionLabel->setText(FormatTimeString(0) + " / " + m_midi_file_duration_time_string);
		ui->PlayProgressSlider->setRange(0, m_midi_file_duration_in_milliseconds);
		ui->PlayProgressSlider->setValue(0);
		ui->PlayProgressSlider->setEnabled(true);
		m_p_wave_chartview->Reset();

		message_string = QString::asprintf("Playing file");
		ui->MessageLabel->setText(message_string);
		m_playback_state_inquiry_timer_id = QObject::startTimer(500);
		m_playback_tick_inquiry_timer_id = QObject::startTimer(PLAYBACK_TICK_INQUIRY_INTERVAL_IN_MILLISECONDS );

		ui->PlayPausePushButton->setEnabled(true);
		SetPlayPauseButtonInPlayState(true);
		ui->SaveWavFilePushButton->setEnabled(true);

		SetTuneStartTimeAndCheckPlayPausePushButtonIconToPlay(0);
		ui->StoreTimbresPushButton->setEnabled(true);
	}while(0);

	message_string += QString::asprintf(" :: <b>%s</b>", m_opened_file_info.fileName().toUtf8().data());
	ui->MessageLabel->setText(message_string);
	return ret;
}

/**********************************************************************************/

void ChiptuneMidiPlayerWidget::EjectMidiFile(void)
{
	if(nullptr != m_p_sequencer_widget){
		delete m_p_sequencer_widget;
	}
	m_p_sequencer_widget = nullptr;

	m_p_audio_player->Stop();
	m_p_tune_manager->SetMidiMessageProvider(nullptr);
	if(nullptr != m_p_mid_song_manager){
		delete m_p_mid_song_manager;
		m_p_mid_song_manager = nullptr;
	}

	if(-1 != m_playback_state_inquiry_timer_id){
		QObject::killTimer(m_playback_state_inquiry_timer_id);
		m_playback_state_inquiry_timer_id = -1;
	}

	if(-1 != m_playback_tick_inquiry_timer_id){
		QObject::killTimer(m_playback_tick_inquiry_timer_id);
		m_playback_tick_inquiry_timer_id = -1;
	}

	ui->PlayPositionLabel->setText("00:00 / 00:00");
	ui->PlayProgressSlider->setValue(0);
	ui->PlayProgressSlider->setEnabled(false);

	ui->TempoLabel->setText("");

	ui->MessageLabel->setText("");

	ui->PlayPausePushButton->setEnabled(false);
	SetPlayPauseButtonInPlayState(false);

	m_p_wave_chartview->Reset();
	ChannelListWidget * const p_channel_list_widget
			= ui->TimbreListWidget->findChild<ChannelListWidget*>();
	if(nullptr != p_channel_list_widget){
		delete ui->TimbreListWidget->findChild<ChannelListWidget*>();
	}
	//delete ui->TimbreListWidget->layout();
	ui->SaveWavFilePushButton->setEnabled(false);
	ui->StoreTimbresPushButton->setEnabled(false);
}

/**********************************************************************************/

#define UNICODE_QUARTER_NOTE_ICON						u8"\u2669" //♩

void ChiptuneMidiPlayerWidget::UpdateTempoLabelText(void)
{
	double current_tempo = m_p_tune_manager->GetCurrentTempo();
	QString tempo_string = QString::asprintf(" = %2.0f", current_tempo);
	do{
		if( 0.1 < abs(current_tempo - (int)(current_tempo + 0.5))){
			tempo_string = QString::asprintf(" = %2.1f", current_tempo);
			break;
		}
	} while(0);

	double playing_tempo = m_p_tune_manager->GetPlayingEffectiveTempo();
	do{
		if(abs(playing_tempo - current_tempo) < 0.1){
			break;
		}

		QString playing_tempo_string = QString::asprintf(" (%2.0f)", playing_tempo);
		if( 0.1 < abs(playing_tempo - (int)(playing_tempo + 0.5))){
			playing_tempo_string = QString::asprintf(" (%2.1f)", playing_tempo);
		}
		tempo_string += playing_tempo_string;
	}while(0);
	ui->TempoLabel->setText(UNICODE_QUARTER_NOTE_ICON + tempo_string);
}

/**********************************************************************************/

void ChiptuneMidiPlayerWidget::SetTuneStartTimeAndCheckPlayPausePushButtonIconToPlay(int start_time_in_milliseconds)
{
	if(true == m_defer_start_play_timer.isActive()){
		m_defer_start_play_timer.stop();
	}
	QObject::disconnect(&m_defer_start_play_timer, nullptr , nullptr, nullptr);
	ui->PlayPositionLabel->setText(FormatTimeString(start_time_in_milliseconds) + " / "
							  + m_midi_file_duration_time_string);
	m_p_tune_manager->SetStartTimeInSeconds(start_time_in_milliseconds/1000.0);

	do
	{
		if(false == IsPlayPauseButtonInPlayState()){
			break;
		}

		std::function<void()> ensure_playing_function = [this]() {
			if(AudioPlayer::PlaybackStatePlaying != m_p_audio_player->GetState()){
				//qDebug() << m_p_audio_player->GetState();
				m_p_audio_player->Play();
			}
		};

		std::function<void()> defer_start_play_function = [this, ensure_playing_function](){
				//qDebug() << m_p_audio_player->GetState();
				if(AudioPlayer::PlaybackStatePlaying != m_p_audio_player->GetState()){
					m_p_audio_player->Play();
				}

				m_defer_start_play_timer.setInterval(30);
				QObject::disconnect(&m_defer_start_play_timer, nullptr , nullptr, nullptr);
				QObject::connect(&m_defer_start_play_timer, &QTimer::timeout, this, ensure_playing_function);
				m_defer_start_play_timer.start();
		};

		QObject::connect(&m_defer_start_play_timer, &QTimer::timeout, this, defer_start_play_function);
		m_defer_start_play_timer.setInterval(100);
		m_defer_start_play_timer.setSingleShot(true);
		m_defer_start_play_timer.start();
	} while(0);
	UpdateTempoLabelText();
	QWidget::activateWindow();
	QWidget::setFocus();
}

/**********************************************************************************/

void ChiptuneMidiPlayerWidget::on_PlayProgressSlider_sliderMoved(int value)
{
	SetTuneStartTimeAndCheckPlayPausePushButtonIconToPlay(value);
}

/**********************************************************************************/

void ChiptuneMidiPlayerWidget::HandleAudioPlayerStateChanged(AudioPlayer::PlaybackState state)
{
	do
	{
		if(state != AudioPlayer::PlaybackStateIdle){
			break;
		}
		if(true == m_p_tune_manager->IsTuneEnding()){
			break;
		}
		if(false == IsPlayPauseButtonInPlayState()){
			break;
		}
		m_p_audio_player->Play();
	}while(0);
}

/**********************************************************************************/

void ChiptuneMidiPlayerWidget::HandlePlayProgressSliderMousePressed(Qt::MouseButton button, int value)
{
	qDebug() << Q_FUNC_INFO;
	do
	{
		if(Qt::LeftButton != button){
			break;
		}
		ui->PlayProgressSlider->setValue(value);
		SetTuneStartTimeAndCheckPlayPausePushButtonIconToPlay(value);
	}while(0);
}

/**********************************************************************************/

void ChiptuneMidiPlayerWidget::HandleChannelOutputEnabled(int channel_index, bool is_enabled)
{
	m_p_tune_manager->SetChannelOutputEnabled(channel_index, is_enabled);
	m_p_sequencer_widget->SetChannelDrawAsEnabled(channel_index, is_enabled);
}

/**********************************************************************************/

void ChiptuneMidiPlayerWidget::HandleMelodicChannelTimbreChanged(int channel_index,
										int waveform,
										int envelope_attack_curve, double envelope_attack_duration_in_seconds,
										int envelope_decay_curve, double envelope_decay_duration_in_seconds,
										int envelope_note_on_sustain_level,
										int envelope_release_curve, double envelope_release_duration_in_seconds,
										int envelope_note_off_hold_sustain_level,
										int envelope_note_off_hold_sustain_curve,
										double envelope_note_off_hold_sustain_duration_in_seconds)
{
	m_p_tune_manager->SetMelodicChannelTimbre((int8_t)channel_index, (int8_t)waveform,
											(int8_t)envelope_attack_curve, (float)envelope_attack_duration_in_seconds,
											(int8_t)envelope_decay_curve, (float)envelope_decay_duration_in_seconds,
											(uint8_t)envelope_note_on_sustain_level,
											(int8_t)envelope_release_curve, (float)envelope_release_duration_in_seconds,
											(uint8_t)envelope_note_off_hold_sustain_level,
											(int8_t)envelope_note_off_hold_sustain_curve,
											(float)envelope_note_off_hold_sustain_duration_in_seconds);
}

/**********************************************************************************/

bool ChiptuneMidiPlayerWidget::eventFilter(QObject *watched, QEvent *event)
{
	bool is_handled = false;
	bool ret = false;
	do
	{
		if(nullptr == QApplication::focusWidget()){
			break;
		}
		if(this == watched){
			break;
		}
		if(false == watched->isWidgetType()){
			break;
		}
	#if 0
		QWidget *p_event_widget = (QWidget*)watched;
		if (false == (p_event_widget == this
				   || QWidget::isAncestorOf(p_event_widget)) ) {
			break;
		}
	#endif

		if(true == watched->QObject::inherits("QAbstractSpinBox")){
			break;
		}

		//QComboBoxListView has triggered, avoid QComboBoxPrivateContainer triggers once
		if(0 == QString::compare(watched->metaObject()->className(), "QComboBoxPrivateContainer") ){
			break;
		}

		if(QEvent::KeyPress != event->type()){
			break;
		}
		QKeyEvent *p_key_event = (QKeyEvent*)event;
		if( false == (Qt::Key_Left == p_key_event->key()
					  || Qt::Key_Right == p_key_event->key()) ){
			break;
		}
		//qDebug() << QApplication::focusWidget()->metaObject()->className();
		//qDebug() << watched->metaObject()->className();
#if 1
		QCoreApplication::sendEvent(this, p_key_event);
#else
		QCoreApplication::postEvent(this, new QKeyEvent(p_key_event->type(), p_key_event->key(),
														p_key_event->modifiers(), p_key_event->text(),
														p_key_event->isAutoRepeat(), p_key_event->count()),
									Qt::HighEventPriority);
#endif
		ret = true;
	} while(0);

	if(false == is_handled){
		ret = QWidget::eventFilter(watched, event);
	}
	return ret;
}

/**********************************************************************************/

void ChiptuneMidiPlayerWidget::timerEvent(QTimerEvent *event)
{
	QWidget::timerEvent(event);
	if(event->timerId() == m_playback_state_inquiry_timer_id){
		UpdateTempoLabelText();
		do
		{
			AudioPlayer::PlaybackState state = m_p_audio_player->GetState();
			if(true == m_p_tune_manager->IsTuneEnding())
			{
				if(AudioPlayer::PlaybackStateIdle == state){
					std::function<void()> rewind_to_head_function = [this]() {
						do
						{
							if(false == m_p_tune_manager->IsTuneEnding()){
								break;
							}
							m_p_tune_manager->SetStartTimeInSeconds(0);
							ui->PlayProgressSlider->setValue(0);
							ui->PlayPositionLabel->setText("00:00 / 00:00");
							m_p_wave_chartview->Reset();
						}while(0);
					};

					ui->PlayProgressSlider->setValue(ui->PlayProgressSlider->maximum());
					ui->PlayPositionLabel->setText(
								m_midi_file_duration_time_string + " / " + m_midi_file_duration_time_string);
					SetPlayPauseButtonInPlayState(false);

					QTimer::singleShot(1000, this, rewind_to_head_function);
					break;
				}
			}

			int elapsed_time_in_milliseconds =
					(int)(m_p_tune_manager->GetCurrentElapsedTimeInSeconds() * 1000);
			ui->PlayPositionLabel->setText(FormatTimeString(elapsed_time_in_milliseconds) + " / "
									  + m_midi_file_duration_time_string);
			ui->PlayProgressSlider->setValue(elapsed_time_in_milliseconds);

		}while(0);
	}

	if(event->timerId() == m_playback_tick_inquiry_timer_id){
		m_p_sequencer_widget->Update();
		m_p_sequencer_widget->Prepare(
					(int)m_p_mid_song_manager->GetMidSongPointer()->TickFromTime(PLAYBACK_TICK_INQUIRY_INTERVAL_IN_MILLISECONDS /1000.0f)
					+ m_p_tune_manager->GetCurrentTick());
	}
}

/**********************************************************************************/

void ChiptuneMidiPlayerWidget::showEvent(QShowEvent *event)
{
	QWidget::showEvent(event);
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
#ifdef Q_OS_WIN
	QWinTaskbarButton *p_win_taskbar_button = new QWinTaskbarButton(this);
	p_win_taskbar_button->setWindow(QWidget::windowHandle());
	QWinTaskbarProgress *p_win_taskbar_progress = p_win_taskbar_button->progress();
	p_win_taskbar_progress->setVisible(true);
	QObject::connect(ui->PlayProgressSlider, &QAbstractSlider::valueChanged,
					 p_win_taskbar_progress, &QWinTaskbarProgress::setValue);
	QObject::connect(ui->PlayProgressSlider, &QAbstractSlider::rangeChanged,
					 p_win_taskbar_progress, &QWinTaskbarProgress::setRange);
#endif
#endif
}

/**********************************************************************************/
void ChiptuneMidiPlayerWidget::closeEvent(QCloseEvent *event)
{
	if(nullptr != m_p_audio_player){
		m_p_audio_player->Stop();
	}
	EjectMidiFile();
	if(nullptr != m_p_audio_player){
		QObject::disconnect(m_p_audio_player, nullptr, m_p_tune_manager, nullptr);
		QObject::disconnect(m_p_tune_manager, nullptr, m_p_audio_player, nullptr);
	}
	QWidget::closeEvent(event);
}

/**********************************************************************************/

void ChiptuneMidiPlayerWidget::dragEnterEvent(QDragEnterEvent* event) { event->acceptProposedAction(); }

/**********************************************************************************/

void ChiptuneMidiPlayerWidget::dragMoveEvent(QDragMoveEvent* event) { event->acceptProposedAction(); }

/**********************************************************************************/

void ChiptuneMidiPlayerWidget::dragLeaveEvent(QDragLeaveEvent* event) { event->accept();}

/**********************************************************************************/

void ChiptuneMidiPlayerWidget::dropEvent(QDropEvent *event)
{
	QWidget::dropEvent(event);

	QString dropped_filename_string = event->mimeData()->urls().at(0).toLocalFile();
	QFileInfo file_info;
	do {
		if(false == event->mimeData()->hasUrls()){
			ui->MessageLabel->setText("No dropped file");
			break;
		}
		if(false == event->mimeData()->urls().at(0).isLocalFile()){
			ui->MessageLabel->setText("Not a local file");
			break;
		}

		file_info = QFileInfo(event->mimeData()->urls().at(0).toLocalFile());
		if(false == file_info.isFile()){
			QString message_string = QString::asprintf("Not a file :: <b>%s<b>", file_info.fileName().toUtf8().data());
			ui->MessageLabel->setText(message_string);
			break;
		}

		LoadAndPlayMidiFile(dropped_filename_string);
	}while(0);
	QWidget::activateWindow();
	QWidget::setFocus();
}

/**********************************************************************************/

void ChiptuneMidiPlayerWidget::keyPressEvent(QKeyEvent *event)
{
	QWidget:: keyPressEvent(event);

	do {
		if(nullptr == m_p_mid_song_manager){
			break;
		}

		if(false == (Qt::Key_Left == event->key() || Qt::Key_Right == event->key()) ){
			break;
		}

		int start_time = ui->PlayProgressSlider->value();
#define KEY_LEFT_RIGHT_DELTA_TIME_IN_SECONDS		(5)
		if(Qt::Key_Left == event->key()){
			start_time -= KEY_LEFT_RIGHT_DELTA_TIME_IN_SECONDS * 1000;
			if(start_time < 0){
				start_time = 0;
			}
		}

		if(Qt::Key_Right == event->key()){
			start_time += KEY_LEFT_RIGHT_DELTA_TIME_IN_SECONDS * 1000;
			if(start_time > m_p_mid_song_manager->GetMidiFileDurationInSeconds() * 1000){
				start_time = m_p_mid_song_manager->GetMidiFileDurationInSeconds() * 1000;
			}
		}

		ui->PlayProgressSlider->setValue(start_time);
		SetTuneStartTimeAndCheckPlayPausePushButtonIconToPlay(start_time);
	} while(0);
}

/**********************************************************************************/

void ChiptuneMidiPlayerWidget::on_OpenMidiFilePushButton_released(void)
{
	QString open_filename_string = QFileDialog::getOpenFileName(this, QString("Open the MIDI File"),
											   QString(),
											   QString("MIDI File (*.mid);;"
											   "All file (*)")
																);

	do {
		if(true == open_filename_string.isNull()){
			break;
		}
		LoadAndPlayMidiFile(open_filename_string);
	} while(0);
}

/**********************************************************************************/

void ChiptuneMidiPlayerWidget::on_SaveWavFilePushButton_released(void)
{
	m_p_audio_player->Stop();
	int current_playing_position = ui->PlayProgressSlider->value();

	do {
		QString suggested_filename_string = QDateTime::currentDateTime().toString("yyyy-MM-dd-hh-mm-ss");
		suggested_filename_string += QString(" ") + m_opened_file_info.baseName();
		suggested_filename_string += ".wav";
		QString save_filename_string = QFileDialog::getSaveFileName(this, QString("Save the Wave File"),
												   suggested_filename_string,
												   QString("Wave File (*.wav);;"
												   "All file (*)")
																	);

		if(true == save_filename_string.isNull()){
			break;
		}

		QString original_text_string = ui->MessageLabel->text();
		ui->MessageLabel->setText(QString("saving file :: ") + QFileInfo(save_filename_string).fileName());
		QWidget::setEnabled(false);
		SaveAsWavFileThread save_as_wav_file_thread(m_p_tune_manager, save_filename_string);
		save_as_wav_file_thread.start(QThread::HighPriority);

		QEventLoop loop;
		QObject::connect(&save_as_wav_file_thread, &QThread::finished, &loop, &QEventLoop::quit);
		do
		{
			loop.exec();
		} while(false == save_as_wav_file_thread.isFinished());

		ui->MessageLabel->setText(original_text_string);
		QWidget::setEnabled(true);
	} while(0);

	SetTuneStartTimeAndCheckPlayPausePushButtonIconToPlay(current_playing_position);
}

/**********************************************************************************/
static inline bool IsInstrumentTimbreIdentical(instrument_timbre_t const * const p_original_timbre,
											   instrument_timbre_t const * const p_compared_timbre)
{
	return p_original_timbre->waveform == p_compared_timbre->waveform
			&& p_original_timbre->envelope_attack_curve == p_compared_timbre->envelope_attack_curve
			&& qRound(1000.0f * p_original_timbre->envelope_attack_duration_in_seconds)
				== qRound(1000.0f * p_compared_timbre->envelope_attack_duration_in_seconds)
			&& p_original_timbre->envelope_decay_curve == p_compared_timbre->envelope_decay_curve
			&& qRound(1000.0f * p_original_timbre->envelope_decay_duration_in_seconds)
				== qRound(1000.0f * p_compared_timbre->envelope_decay_duration_in_seconds)
			&& p_original_timbre->envelope_note_on_sustain_level
				== p_compared_timbre->envelope_note_on_sustain_level
			&& p_original_timbre->envelope_release_curve == p_compared_timbre->envelope_release_curve
			&& qRound(1000.0f * p_original_timbre->envelope_release_duration_in_seconds)
				== qRound(1000.0f * p_compared_timbre->envelope_release_duration_in_seconds)
			&& p_original_timbre->envelope_note_off_hold_sustain_level
				== p_compared_timbre->envelope_note_off_hold_sustain_level
			&& p_original_timbre->envelope_note_off_hold_sustain_curve
				== p_compared_timbre->envelope_note_off_hold_sustain_curve
			&& qRound(1000.0f * p_original_timbre->envelope_note_off_hold_sustain_duration_in_seconds)
				== qRound(1000.0f * p_compared_timbre->envelope_note_off_hold_sustain_duration_in_seconds);
}

/**********************************************************************************/
static instrument_timbre_t GetChannelInstrumentTimbreFromGUI(ChannelListWidget * const p_channel_list_widget,
													  int const channel_index)
{
	int waveform;
	int envelope_attack_curve; double envelope_attack_duration_in_seconds;
	int envelope_decay_curve; double envelope_decay_duration_in_seconds;
	int envelope_note_on_sustain_level;
	int envelope_release_curve; double envelope_release_duration_in_seconds;
	int envelope_note_off_hold_sustain_level;
	int envelope_note_off_hold_sustain_curve;
	double envelope_note_off_hold_sustain_duration_in_seconds;
	p_channel_list_widget->GetMelodicChannelTimbre(channel_index,
							&waveform, &envelope_attack_curve, &envelope_attack_duration_in_seconds,
							&envelope_decay_curve, &envelope_decay_duration_in_seconds,
							&envelope_note_on_sustain_level,
							&envelope_release_curve, &envelope_release_duration_in_seconds,
							&envelope_note_off_hold_sustain_level,
							&envelope_note_off_hold_sustain_curve,
							&envelope_note_off_hold_sustain_duration_in_seconds);

	return GetInstrumentTimbre(waveform,
							   envelope_attack_curve,
							   (float)envelope_attack_duration_in_seconds,
							   envelope_decay_curve,
							   (float)envelope_decay_duration_in_seconds,
							   envelope_note_on_sustain_level,
							   envelope_release_curve,
							   (float)envelope_release_duration_in_seconds,
							   envelope_note_off_hold_sustain_level,
							   envelope_note_off_hold_sustain_curve,
							   (float)envelope_note_off_hold_sustain_duration_in_seconds);
}

/**********************************************************************************/
int ChiptuneMidiPlayerWidget::ApplyMelodicChannelInstrumentTimbre(
		ChannelListWidget * const p_channel_list_widget,
		int channel_index,
		instrument_timbre_t const * const p_instrument_timbre)
{
	int ret = -1;
	do
	{
		if(nullptr == p_channel_list_widget){
			break;
		}
		if(MIDI_PERCUSSION_CHANNEL == channel_index){
			ret = 1;
			break;
		}

		instrument_timbre_t instrument_timbre = GetDefaultInstrumentTimbre();
		if(nullptr != p_instrument_timbre){
			instrument_timbre = *p_instrument_timbre;
		}

		instrument_timbre_t const channel_instrument_timbre
				= GetChannelInstrumentTimbreFromGUI(p_channel_list_widget, channel_index);
		if(true == IsInstrumentTimbreIdentical(&instrument_timbre, &channel_instrument_timbre)){
			ret = 1;
			break;
		}

		p_channel_list_widget->SetMelodicChannelTimbre(
					channel_index,
					instrument_timbre.waveform,
					instrument_timbre.envelope_attack_curve,
					instrument_timbre.envelope_attack_duration_in_seconds,
					instrument_timbre.envelope_decay_curve,
					instrument_timbre.envelope_decay_duration_in_seconds,
					instrument_timbre.envelope_note_on_sustain_level,
					instrument_timbre.envelope_release_curve,
					instrument_timbre.envelope_release_duration_in_seconds,
					instrument_timbre.envelope_note_off_hold_sustain_level,
					instrument_timbre.envelope_note_off_hold_sustain_curve,
					instrument_timbre.envelope_note_off_hold_sustain_duration_in_seconds,
					true);
		m_p_tune_manager->SetMelodicChannelTimbre(
					(int8_t)channel_index,
					instrument_timbre.waveform,
					instrument_timbre.envelope_attack_curve,
					instrument_timbre.envelope_attack_duration_in_seconds,
					instrument_timbre.envelope_decay_curve,
					instrument_timbre.envelope_decay_duration_in_seconds,
					instrument_timbre.envelope_note_on_sustain_level,
					instrument_timbre.envelope_release_curve,
					instrument_timbre.envelope_release_duration_in_seconds,
					instrument_timbre.envelope_note_off_hold_sustain_level,
					instrument_timbre.envelope_note_off_hold_sustain_curve,
					instrument_timbre.envelope_note_off_hold_sustain_duration_in_seconds);
		ret = 0;
	}while(0);
	return ret;
}

/**********************************************************************************/
int ChiptuneMidiPlayerWidget::LoadAndApplyTimbres(void)
{
	QMap<int8_t, instrument_timbre_t> ini_instrument_timbre_map;
	int ret = 0;

	do {
		if(nullptr == m_p_mid_song_manager){
			break;
		}
		InstrumentTimbreIniFile timbre_ini_file(INSTRUMENT_TIMBRES_INI_FILE_NAME_STRING);
		ret = timbre_ini_file.ReadTimbres(&ini_instrument_timbre_map);
		if(-1 == ret){
			break;
		}

		ChannelListWidget * const p_channel_list_widget =
				ui->TimbreListWidget->findChild<ChannelListWidget*>();
		if(nullptr == p_channel_list_widget){
			break;
		}

		QList<QPair<int, int>> const channel_instrument_pair_list =
				m_p_tune_manager->GetChannelInstrumentPairList();
		for(int i = 0; i < channel_instrument_pair_list.size(); i++){
			int const channel_index = channel_instrument_pair_list.at(i).first;
			int const channel_instrument_code = channel_instrument_pair_list.at(i).second;
			do
			{
				if(MIDI_PERCUSSION_CHANNEL == channel_index){
					break;
				}

				{
					instrument_timbre_t const * p_instrument_timbre = nullptr;
					instrument_timbre_t ini_instrument_timbre;
					if(true == ini_instrument_timbre_map.contains((int8_t)channel_instrument_code)){
						ini_instrument_timbre = ini_instrument_timbre_map.value((int8_t)channel_instrument_code);
						p_instrument_timbre = &ini_instrument_timbre;
					}
					int const apply_timbre_ret =
							ApplyMelodicChannelInstrumentTimbre(p_channel_list_widget,
																channel_index,
																p_instrument_timbre);
					if(0 != apply_timbre_ret){
						break;
					}
				}
				qInfo() << Q_FUNC_INFO
						<< "applied timbre,"
						<< "channel =" << channel_index
						<< "instrument =" << GetInstrumentNameString(channel_instrument_code);
			}while(0);
		}
	} while(0);

	return ret;
}

/**********************************************************************************/
void ChiptuneMidiPlayerWidget::on_LoadTimbresPushButton_toggled(bool is_checked)
{
	do {
		if(nullptr == m_p_mid_song_manager){
			break;
		}
		ChannelListWidget * const p_channel_list_widget = ui->TimbreListWidget->findChild<ChannelListWidget*>();
		if(nullptr == p_channel_list_widget){
			break;
		}

		if(false == is_checked){
			QList<QPair<int, int>> const channel_instrument_pair_list =
					m_p_tune_manager->GetChannelInstrumentPairList();
			for(int i = 0; i < channel_instrument_pair_list.size(); i++){
				int const channel_index = channel_instrument_pair_list.at(i).first;
				int const channel_instrument_code = channel_instrument_pair_list.at(i).second;
				int const apply_timbre_ret =
						ApplyMelodicChannelInstrumentTimbre(
							p_channel_list_widget, channel_index, nullptr);
				if(0 != apply_timbre_ret){
					continue;
				}
				qInfo() << Q_FUNC_INFO
						<< "recovered default timbre,"
						<< "channel =" << channel_index
						<< "instrument =" << GetInstrumentNameString(channel_instrument_code);
			}
			break;
		}

		int const ret = LoadAndApplyTimbres();
		if(-1 == ret){
			ui->LoadTimbresPushButton->setChecked(false);
			QMessageBox::warning(this, QStringLiteral("Load Timbres"),
								 tr("%1 not found.").arg(INSTRUMENT_TIMBRES_INI_FILE_NAME_STRING));
			break;
		}
	}while(0);
}

/**********************************************************************************/
void ChiptuneMidiPlayerWidget::on_StoreTimbresPushButton_released(void)
{
	InstrumentTimbreIniFile timbre_ini_file(INSTRUMENT_TIMBRES_INI_FILE_NAME_STRING);

	QMap<int8_t, instrument_timbre_t> ini_instrument_timbre_map;
	timbre_ini_file.ReadTimbres(&ini_instrument_timbre_map);
	QList<QPair<int, int>> const channel_instrument_pair_list = m_p_tune_manager->GetChannelInstrumentPairList();
	ChannelListWidget * const p_channel_list_widget = ui->TimbreListWidget->findChild<ChannelListWidget*>();
	do
	{
		if(nullptr == p_channel_list_widget){
			break;
		}
		bool is_changed = false;
		for(int i = 0; i < channel_instrument_pair_list.size(); i++){
			int const channel_index = channel_instrument_pair_list.at(i).first;
			int const channel_instrument_code = channel_instrument_pair_list.at(i).second;
			if(MIDI_PERCUSSION_CHANNEL == channel_index){
				continue;
			}
			if(false == p_channel_list_widget->IsOutputEnabled(channel_index)){
				continue;
			}

			instrument_timbre_t const channel_instrument_timbre
					= GetChannelInstrumentTimbreFromGUI(p_channel_list_widget, channel_index);

			if(false == ini_instrument_timbre_map.contains((int8_t)channel_instrument_code)){
				instrument_timbre_t const default_instrument_timbre = GetDefaultInstrumentTimbre();
				if(true == IsInstrumentTimbreIdentical(&default_instrument_timbre, &channel_instrument_timbre)){
					continue;
				}
				is_changed = true;
				break;
			}

			instrument_timbre_t const loaded_instrument_timbre
					= ini_instrument_timbre_map.value((int8_t)channel_instrument_code);
			if(false == IsInstrumentTimbreIdentical(&loaded_instrument_timbre, &channel_instrument_timbre)){
				is_changed = true;
				break;
			}
		}

		if(false == is_changed){
			break;
		}
		if(QMessageBox::No == QMessageBox::question(this, QStringLiteral("Store Timbres"),
													tr("Store changed timbres to the INI file?"))){
			break;
		}

		for(int i = 0; i < channel_instrument_pair_list.size(); i++){
			int const channel_index = channel_instrument_pair_list.at(i).first;
			int const channel_instrument_code = channel_instrument_pair_list.at(i).second;
			do
			{
				if(MIDI_PERCUSSION_CHANNEL == channel_index){
					break;
				}
				if(false == p_channel_list_widget->IsOutputEnabled(channel_index)){
					break;
				}

				instrument_timbre_t const channel_instrument_timbre
						= GetChannelInstrumentTimbreFromGUI(p_channel_list_widget, channel_index);
				bool is_to_write = true;
				do
				{
					instrument_timbre_t const default_instrument_timbre = GetDefaultInstrumentTimbre();
					if(true == IsInstrumentTimbreIdentical(&default_instrument_timbre,
														   &channel_instrument_timbre)){
						is_to_write = false;
						if(true == ini_instrument_timbre_map.contains((int8_t)channel_instrument_code)){
							timbre_ini_file.RemoveTimbre((int8_t)channel_instrument_code);
							qInfo() << Q_FUNC_INFO
									<< "removed stored timbre,"
									<< "channel =" << channel_index
									<< "instrument =" << GetInstrumentNameString(channel_instrument_code)
									<< "reverted to default";
						}
						break;
					}

					if(true == ini_instrument_timbre_map.contains((int8_t)channel_instrument_code)){
						instrument_timbre_t const ini_instrument_timbre
								= ini_instrument_timbre_map.value((int8_t)channel_instrument_code);
						if(true == IsInstrumentTimbreIdentical(&ini_instrument_timbre,
															   &channel_instrument_timbre)){
							is_to_write = false;
						}
					}
				}while(0);
				if(false == is_to_write){
					break;
				}

				timbre_ini_file.WriteTimbre((int8_t)channel_instrument_code,
											channel_instrument_timbre.waveform,
											channel_instrument_timbre.envelope_attack_curve,
											channel_instrument_timbre.envelope_attack_duration_in_seconds,
											channel_instrument_timbre.envelope_decay_curve,
											channel_instrument_timbre.envelope_decay_duration_in_seconds,
											channel_instrument_timbre.envelope_note_on_sustain_level,
											channel_instrument_timbre.envelope_release_curve,
											channel_instrument_timbre.envelope_release_duration_in_seconds,
											channel_instrument_timbre.envelope_note_off_hold_sustain_level,
											channel_instrument_timbre.envelope_note_off_hold_sustain_curve,
											channel_instrument_timbre.envelope_note_off_hold_sustain_duration_in_seconds);
				qInfo() << Q_FUNC_INFO
						<< "stored timbre,"
						<< "channel =" << channel_index
						<< "instrument =" << GetInstrumentNameString(channel_instrument_code);
			}while(0);
		}

		if(true == ui->LoadTimbresPushButton->isChecked()){
			LoadAndApplyTimbres();
		}
	} while(0);
}

/**********************************************************************************/

void ChiptuneMidiPlayerWidget::on_EjectPushButton_released(void)
{
	EjectMidiFile();
}

/**********************************************************************************/

#define UNICODE_PLAY_ICON							(u8"▶️")
#define UNICODE_PAUSE_ICON							(u8"⏸️")
#define UNICODE_BLACK_RIGHT_POINTING_TRANGLE		(u8"\u25B6") // ▷
#define UNICAODE_DOUBLE_VERTICAL_LINE				(u8"\u2016") // ‖


#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
#define PLAY_ICON									(UNICODE_PLAY_ICON)
#define PAUSE_ICON									(UNICODE_PAUSE_ICON)
#endif
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
#define PLAY_ICON									(UNICODE_BLACK_RIGHT_POINTING_TRANGLE)
#define PAUSE_ICON									(UNICAODE_DOUBLE_VERTICAL_LINE)
#endif

bool ChiptuneMidiPlayerWidget::IsPlayPauseButtonInPlayState(void)
{
	bool is_play_state = false;
	do
	{
		if(ui->PlayPausePushButton->text() == QString(PLAY_ICON)){
				break;
		}
		is_play_state = true;
	}while(0);
	return is_play_state;
}

/**********************************************************************************/

void ChiptuneMidiPlayerWidget::SetPlayPauseButtonInPlayState(bool is_play_state)
{
	do {
		if(true == is_play_state){
			ui->PlayPausePushButton->setText(PAUSE_ICON);
			break;
		}
		ui->PlayPausePushButton->setText(PLAY_ICON);
	} while(0);
}

/**********************************************************************************/

void ChiptuneMidiPlayerWidget::on_PlayPausePushButton_released(void)
{
	do {
		if(false == IsPlayPauseButtonInPlayState()){
			SetPlayPauseButtonInPlayState(true);
			m_p_audio_player->Play();
			break;
		}

		SetPlayPauseButtonInPlayState(false);
		m_p_audio_player->Pause();
	} while(0);

	QWidget::setFocus();
}

/**********************************************************************************/

void ChiptuneMidiPlayerWidget::on_AllOutputDisabledPushButton_released(void)
{
	do {
		if(nullptr == ui->TimbreListWidget->layout()){
			break;
		}
		ChannelListWidget *p_channellist_widget = (ChannelListWidget*)ui->TimbreListWidget->layout()->itemAt(0)->widget();
		p_channellist_widget->SetAllOutputEnabled(false);
	} while(0);

}

/**********************************************************************************/

void ChiptuneMidiPlayerWidget::on_AllOutputEnabledPushButton_released(void)
{
	do {
		if(nullptr == ui->TimbreListWidget->layout()){
			break;
		}
		ChannelListWidget *p_channellist_widget = (ChannelListWidget*)ui->TimbreListWidget->layout()->itemAt(0)->widget();
		p_channellist_widget->SetAllOutputEnabled(true);
	} while(0);
}

/**********************************************************************************/

void ChiptuneMidiPlayerWidget::on_PitchShiftSpinBox_valueChanged(int i)
{
	ui->PitchShiftSpinBox->setPrefix("");
	if(i > 0){
		ui->PitchShiftSpinBox->setPrefix("+");
	}

	m_p_tune_manager->SetPitchShift((int8_t)i);
}

/**********************************************************************************/

void ChiptuneMidiPlayerWidget::on_PlayingSpeedRatioComboBox_currentIndexChanged(int i)
{
	Q_UNUSED(i);
	m_p_tune_manager->SetPlayingSpeedRatio(ui->PlayingSpeedRatioComboBox->currentText().split("x").at(1).toDouble());
}
