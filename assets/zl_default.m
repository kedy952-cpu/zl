// makes ZL.app the default program for .zl files (install.sh builds and runs this once)
#import <Foundation/Foundation.h>
#import <CoreServices/CoreServices.h>
int main(void){
    OSStatus s = LSSetDefaultRoleHandlerForContentType(CFSTR("org.zl-lang.source"), kLSRolesAll, CFSTR("org.zl-lang.launcher"));
    return s == noErr ? 0 : 1;
}
