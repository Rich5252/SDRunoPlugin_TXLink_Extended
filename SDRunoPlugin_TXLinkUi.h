#pragma once

#include <unoevent.h>
#include <future>
#include <functional>
#include <memory>
#include <mutex>

#include "SDRunoSDK.h"

// Forward references
class SDRunoPlugin_TXLink;
class SDRunoPlugin_TXLinkForm;


class SDRunoPlugin_TXLinkUi
{

public:
	SDRunoPlugin_TXLinkUi(SDRunoPlugin_TXLink& parent, IUnoPluginController& controller);
	~SDRunoPlugin_TXLinkUi();

	void UiHandleEvent(const UnoEvent& evt);
	void RequestDllUnload();

	void StartFormThread();			//starts the form thread if not already started
	void RunForm();				// Show and execute the form on its own thread

	void _updateTX_AnnoEntry(std::string tag, std::string tim, long long freq);
	void _updateRX_AnnoEntry(std::string tag, std::string tim, long long freq);

	std::shared_ptr<SDRunoPlugin_TXLinkForm> m_form;

	// Thread-safe snapshot of m_form. Returns nullptr until the form thread has
	// finished constructing the form, so callers on other threads (SDRuno event
	// thread, RTTY/Tuner servers) MUST check the result before use.
	std::shared_ptr<SDRunoPlugin_TXLinkForm> GetFormPtr();

	std::atomic<bool> FormPrepareUnloadRequest = false;		//used to signal form ops for closure
	std::atomic<bool> FormExitAllRequest = false;		//used to signal form ops for closure
	void ShutdownFormThread();
	std::thread m_thread;

	// Member function to get the future.
	std::future<void> get_exit_future() {
		return m_exitPromise.get_future();
	}
	std::promise<void> m_exitPromise;

private:
	
	SDRunoPlugin_TXLink & m_parent;

	std::function<void()> m_cleanup_task;

	bool m_started;

	std::mutex m_lock;
	std::mutex m_lock1;

	IUnoPluginController & m_controller;

	std::future<void> m_exitFuture;

	std::string UnoEventTypeToString(UnoEvent::UnoEventType eventType);
};
