// en_50k.txt on stdin -> "word count kind" for real English words; kind c = only valid with a capital (a name)
#import <Cocoa/Cocoa.h>
int main(){@autoreleasepool{NSSpellChecker*s=NSSpellChecker.sharedSpellChecker;char w[128];long n;while(scanf("%127s %ld",w,&n)==2)@autoreleasepool{NSString*a=@(w);if(!a)continue;
 BOOL(^ok)(NSString*)=^BOOL(NSString*q){return [s checkSpellingOfString:q startingAt:0 language:@"en" wrap:NO inSpellDocumentWithTag:0 wordCount:NULL].length==0;};
 if([a rangeOfCharacterFromSet:[[NSCharacterSet characterSetWithCharactersInString:@"abcdefghijklmnopqrstuvwxyz"] invertedSet]].length)continue; if(a.length==1&&![@"ai" containsString:a])continue;
 if(ok(a))printf("%s %ld w\n",w,n);else if(ok(a.capitalizedString))printf("%s %ld c\n",w,n);}}}
