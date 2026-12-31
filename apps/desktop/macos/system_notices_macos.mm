// system_notices.hpp on macOS: UNUserNotificationCenter.
#import <Foundation/Foundation.h>
#import <UserNotifications/UserNotifications.h>

#include <mutex>
#include <utility>

#include "system_notices.hpp"

namespace {

struct Shared {
    std::mutex mutex;
    std::vector<std::string> clicks;
    std::vector<std::string> errors;
    std::function<void()> wake;
};

// Never destroyed: the notification center may still report a click while the process ends.
Shared& shared() {
    static Shared& s = *new Shared;
    return s;
}

void report(std::vector<std::string> Shared::* list, std::string text) {
    std::function<void()> wake;
    {
        std::lock_guard lock(shared().mutex);
        (shared().*list).push_back(std::move(text));
        wake = shared().wake;
    }
    if (wake)
        wake();
}

NSString* ns(const std::string& s) {
    NSString* out = [NSString stringWithUTF8String:s.c_str()];
    return out != nil ? out : @"";
}

// The framework aborts a program that is not in an app bundle.
bool in_bundle() {
    return NSBundle.mainBundle.bundleIdentifier != nil;
}

// Every call that may wait for the notification service, in order.
dispatch_queue_t queue() {
    static dispatch_queue_t q = dispatch_queue_create("org.agentdesk.notices", DISPATCH_QUEUE_SERIAL);
    return q;
}

}  // namespace

@interface AgentDeskNoticeDelegate : NSObject <UNUserNotificationCenterDelegate>
@end

@implementation AgentDeskNoticeDelegate
- (void)userNotificationCenter:(UNUserNotificationCenter*)center
    didReceiveNotificationResponse:(UNNotificationResponse*)response
             withCompletionHandler:(void (^)(void))done {
    (void)center;
    report(&Shared::clicks, response.notification.request.identifier.UTF8String);
    done();
}

// Without this macOS shows nothing while the app is in front; AgentDesk decides that itself.
- (void)userNotificationCenter:(UNUserNotificationCenter*)center
       willPresentNotification:(UNNotification*)notification
         withCompletionHandler:(void (^)(UNNotificationPresentationOptions))done {
    (void)center;
    (void)notification;
    done(UNNotificationPresentationOptionBanner | UNNotificationPresentationOptionList);
}
@end

namespace agentdesk::desktop::system_notices {

void start(std::function<void()> wake) {
    {
        std::lock_guard lock(shared().mutex);
        shared().wake = std::move(wake);
    }
    if (!in_bundle())
        return;
    // Set before the window opens, so the click that started the app has somewhere to go. The
    // center holds its delegate weakly.
    static AgentDeskNoticeDelegate* delegate = [[AgentDeskNoticeDelegate alloc] init];
    UNUserNotificationCenter.currentNotificationCenter.delegate = delegate;
}

void post(Notice notice) {
    if (!in_bundle()) {
        report(&Shared::errors, "macOS shows notifications only for an app started from its bundle");
        return;
    }
    dispatch_async(queue(), ^{
        UNUserNotificationCenter* center = UNUserNotificationCenter.currentNotificationCenter;
        // Asks the person the first time; afterwards macOS answers by itself.
        [center requestAuthorizationWithOptions:UNAuthorizationOptionAlert | UNAuthorizationOptionSound
                              completionHandler:^(BOOL granted, NSError* error) {
                                  if (!granted)
                                      report(&Shared::errors,
                                             error != nil ? error.localizedDescription.UTF8String
                                                          : "System Settings has notifications turned off for "
                                                            "AgentDesk");
                              }];
        UNMutableNotificationContent* content = [[UNMutableNotificationContent alloc] init];
        content.title = ns(notice.title);
        content.body = ns(notice.body);
        // The same identifier replaces the older one.
        UNNotificationRequest* request = [UNNotificationRequest requestWithIdentifier:ns(notice.tag)
                                                                              content:content
                                                                              trigger:nil];
        [center addNotificationRequest:request
                 withCompletionHandler:^(NSError* error) {
                     if (error != nil)
                         report(&Shared::errors, error.localizedDescription.UTF8String);
                 }];
    });
}

void withdraw(std::string tag) {
    if (!in_bundle())
        return;
    dispatch_async(queue(), ^{
        NSArray<NSString*>* ids = @[ ns(tag) ];
        UNUserNotificationCenter* center = UNUserNotificationCenter.currentNotificationCenter;
        [center removePendingNotificationRequestsWithIdentifiers:ids];
        [center removeDeliveredNotificationsWithIdentifiers:ids];
    });
}

std::vector<std::string> take_clicks() {
    std::lock_guard lock(shared().mutex);
    return std::exchange(shared().clicks, {});
}

std::vector<std::string> take_errors() {
    std::lock_guard lock(shared().mutex);
    return std::exchange(shared().errors, {});
}

bool asks_permission() {
    return true;
}

}  // namespace agentdesk::desktop::system_notices
