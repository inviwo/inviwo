# File Caching

New file caching processors have been added:
 * `Volume File Cache`
 * `Layer File Cache`
 * `Mesh File Cache`
 * `JSON File Cache`
 * `DataFrame File Cache`

They can be used to "cache" results from steps within the network. Just drop a File Cache processor onto a connection, and it will capture the state of all the processors above it in a hash and then save its data to disk.
If the same state happens at a later point, the processor will load the data from disk, and the potentially expensive computation above can be avoided.

The screenshot below shows an example where we have cached the results of an "expensive"  `Volume Creator`.
Here we have reloaded the network and can note that the `Volume Creator` has not been run since the `File Cache` was able to provide the data.
![File cache example](images/filecache.png)

For the File Cache processor to work you have to provide an existing directory to store caches in. The processor will never remove any caches, so you might want to do that manually periodically.

A `FileCache` can easily be registered for other data types.
```cpp
registerProcessor<FileCache<MyDataType>>();
```
It requires that at least one pair of `DataReader` and `DataWriter` with the same `FileExtension` is registered for the data type.
