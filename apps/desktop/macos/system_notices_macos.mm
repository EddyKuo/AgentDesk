// system_notices.hpp on macOS: UNUserNotificationCenter.
#import <Foundation/Foundation.h>
#import <UserNotifications/UserNotifications.h>

#include <mutex>
#include <utility>

#include "system_notices.hpp"

namespace {

using agentdesk::desktop::system_notices::Failure;

struct Shared {
    std::mutex mutex;
    std::vector<std::string> clicks;
    std::vector<Failure> failures;
    std::function<void()> wake;
};

// Never destroyed: the notification center may still report a click while the process ends.
Shared& shared() {
    static Shared& s = *new Shared;
    return s;
}

template <typename T>
void report(std::vector<T> Shared::* list, T item) {
    std::function<void()> wake;
    {
        std::lock_guard lock(shared().mutex);
        (shared().*list).push_back(std::move(item));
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
    report(&Shared::clicks, std::string(response.notification.request.identifier.UTF8String));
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
        report(&Shared::failures,
               Failure{notice.tag, "macOS shows notifications only for an app started from its bundle"});
        return;
    }
    dispatch_async(queue(), ^{
        UNUserNotificationCenter* center = UNUserNotificationCenter.currentNotificationCenter;
        UNMutableNotificationContent* content = [[UNMutableNotificationContent alloc] init];
        content.title = ns(notice.title);
        content.body = ns(notice.body);
        // The same identifier replaces the older one.
        UNNotificationRequest* request = [UNNotificationRequest requestWithIdentifier:ns(notice.tag)
                                                                              content:content
                                                                              trigger:nil];
        void (^failed)(NSError*) = ^(NSError* error) {
            report(&Shared::failures,
                   Failure{notice.tag, error != nil ? error.localizedDescription.UTF8String
                                                    : "System Settings has notifications turned off for "
                                                      "AgentDesk"});
        };
        // Asks the person the first time; afterwards macOS answers by itself. One sent before the
        // answer would be lost.
        [center requestAuthorizationWithOptions:UNAuthorizationOptionAlert | UNAuthorizationOptionSound
                              completionHandler:^(BOOL granted, NSError* error) {
                                  if (!granted) {
                                      failed(error);
                                      return;
                                  }
                                  [center addNotificationRequest:request
                                           withCompletionHandler:^(NSError* refused) {
                                               if (refused != nil)
                                                   failed(refused);
                                           }];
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

std::vector<Failure> take_failures() {
    std::lock_guard lock(shared().mutex);
    return std::exchange(shared().failures, {});
}

bool asks_permission() {
    return true;
}

}  // namespace agentdesk::desktop::system_notices
